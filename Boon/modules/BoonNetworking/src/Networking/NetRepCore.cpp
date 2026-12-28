#include "Networking/NetRepCore.h"
#include "Networking/NetScene.h"
#include "Networking/NetDriver.h"

#include "Scene/Scene.h"
#include "Scene/GameObject.h"
#include "Component/UUIDComponent.h"

namespace Boon
{
    NetRepCore::NetRepCore()
    {
        
    }

    void NetRepCore::ProcessPacket(NetScene& scene, NetPacket& pkt, NetConnection*)
    {
        if (!scene.GetDriver()->IsClient()) return;
        const auto tick = pkt.GetServerTick();
        if (tick && m_ReceivedTick && static_cast<int32_t>(tick - m_ReceivedTick) <= 0)
            return;
        auto& ser = pkt.GetSerializer();
        const auto available = [&] { return ser.Size() - ser.GetReadBitPos() / 8; };
        if (available() < sizeof(uint16_t)) return;

        uint16_t objectCount = ser.Read<uint16_t>();

        NetRepRegistry& reg = NetRepRegistry::Get();

        for (int i = 0; i < objectCount; i++)
        {
            if (available() < sizeof(UUID) + sizeof(uint8_t)) return;
            UUID uuid = ser.Read<UUID>();

            GameObject obj = scene.GetGameObjectByUUID(uuid);
            uint8_t compCount = ser.Read<uint8_t>();

            for (int c = 0; c < compCount; c++)
            {
                if (available() < sizeof(BClassID) + 2 * sizeof(uint32_t)) return;
                BClassID compId = ser.Read<BClassID>();
                uint32_t dirtyMask = ser.ReadBits(32);
                uint32_t blobSize = ser.Read<uint32_t>();

                // Raw byte blob of modified properties
                if (!blobSize || blobSize > available()) return;
                Buffer temp(blobSize);
                ser.ReadBytes(temp.Data(), blobSize);

                ReplicatedClass& comp = reg.GetClass(compId);
                // Consume even unknown objects so the next object stays aligned.
                if (!comp.cls || !obj.IsValid() || !obj.HasComponent<NetIdentity>())
                    continue;

                if (!comp.serializer)
                {
                    size_t expected = 0;
                    for (const auto& fields : comp.fields)
                        for (const auto& [flag, field] : fields)
                            if (dirtyMask & flag) expected += field.Size();
                    if (expected != blobSize) return;
                }

                if (!comp.cls->hasComponent(obj))
                {
                    comp.cls->addComponent(obj);
                }

                if (comp.serializer)
                {
                    BinarySerializer compSerializer{ temp };
                    comp.serializer->Deserialize(compSerializer, obj);
                    continue;
                }

                void* pInstance = comp.cls->getComponent(obj);

                uint8_t* cursor = temp.Data();

                for (auto& propSet : comp.fields)
                {
                    for (auto& [flag, repField] : propSet)
                    {
                        if (dirtyMask & flag)
                        {
                            uint8_t* dst = (uint8_t*)pInstance + repField.Offset();
                            std::memcpy(dst, cursor, repField.Size());
                            cursor += repField.Size();
                        }
                    }
                }
            }
        }
        if (tick)
        {
            m_ReceivedTick = tick;
            scene.GetDriver()->AcceptSnapshot(tick, pkt.GetTickRate());
        }
    }


    // ---------------------------------------------------------------------
    // Server-side: gather changes & send replication packets
    // ---------------------------------------------------------------------
    void NetRepCore::Update(NetScene& scene)
    {
        Scene& s = scene.GetScene();
        // Rebase all peers on join and periodically, even if the last delta
        // was dropped and the object has since stopped changing.
        const auto now = std::chrono::steady_clock::now();
        const auto rate = scene.GetDriver()->GetSnapshotRate();
        const auto tick = scene.GetDriver()->GetServerTick();
        if (rate && (!tick || tick == m_SendTick)) return;
        const bool full = now >= m_NextSnapshot;
        if (full) m_NextSnapshot = now + std::chrono::milliseconds(500);

        BinarySerializer ser;

        uint16_t objectCount = 0;
        ser.Write<uint16_t>(0); 

        size_t objectCountByteOffset = 0; // always 0 since write pos starts at 0

        NetRepRegistry& reg = NetRepRegistry::Get();


        auto view = s.GetAllGameObjectsWith<NetIdentity>();
        for (auto entity : view)
        {
            GameObject obj{entity, &s};
            auto& id = obj.GetComponent<NetIdentity>();
            if (!id.bReplicates || !id.IsAuthority())
                continue;

            ReplicationState& state = m_StateCache[id.NetId];
            state.uuid = id.NetId;

            // -------------------------------------
            // Check all components first
            // -------------------------------------
            struct ComponentDelta
            {
                BClassID clsId;
                uint32_t dirtyMask;
                Buffer   blob;
            };

            std::vector<ComponentDelta> dirtyComps;
            dirtyComps.reserve(4);

            reg.ForEach([&](ReplicatedClass& comp)
                {
                    if (!obj.HasComponentByClass(comp.cls))
                        return;

                    if (comp.serializer)
                    {
                        if (!full && !comp.serializer->IsDirty(obj)) return;
                        BinarySerializer serializer{};
                        if (full) comp.serializer->SerializeFull(serializer, obj);
                        else comp.serializer->Serialize(serializer, obj);
                        if (!serializer.Size()) return;
                        dirtyComps.push_back({ comp.cls->hash, 0, serializer.GetBuffer() });
                        return;
                    }

                    void* inst = comp.cls->getComponent(obj);
                    ReplicatedInstance& repInst = state.components[comp.cls];
                    if (!repInst.pObject)
                    {
                        repInst.pObject = &comp;
                        repInst.snapshot = Buffer(comp.size);
                    }

                    uint32_t dirtyMask = 0;
                    Buffer blob;
                    for (auto& propSet : comp.fields)
                    {
                        for (auto& [flag, rf] : propSet)
                        {
                            uint8_t* cur = (uint8_t*)inst + rf.Offset();
                            uint8_t* old = repInst.snapshot.DataAt(rf.Packedoffset);

                            // Keep a pose and its input acknowledgement atomic under packet loss.
                            // This also repairs a lost final movement without a reliable full refresh.
                            if (full || (rate && comp.cls->hash == FNV1a32("NetTransform3D")) ||
                                memcmp(cur, old, rf.Size()) != 0)
                            {
                                dirtyMask |= flag;
                                blob.WriteRaw(cur, rf.Size());
                                std::memcpy(old, cur, rf.Size());
                            }
                        }
                    }

                    if (dirtyMask != 0)
                    {
                        dirtyComps.push_back({ comp.cls->hash, dirtyMask, blob });
                    }
                });

            if (dirtyComps.empty())
                continue;  // do NOT write this object

            // -------------------------------------
            // Write object to stream
            // -------------------------------------
            ser.Write(id.NetId);

            uint8_t numComps = (uint8_t)dirtyComps.size();
            ser.Write<uint8_t>(numComps);

            for (auto& dc : dirtyComps)
            {
                ser.Write<BClassID>(dc.clsId);
                ser.WriteBits(dc.dirtyMask, 32);
                uint32_t sz = static_cast<uint32_t>(dc.blob.Size());
                ser.Write<uint32_t>(sz);
                ser.WriteBytes(dc.blob.Data(), sz);
            }

            objectCount++;
        };

        // Patch objectCount
        std::memcpy(ser.GetBuffer().Data() + objectCountByteOffset, &objectCount, sizeof(objectCount));

        if (!rate && objectCount == 0)
            return;

        NetPacket pkt(ENetPacketType::Replication);
        // Empty fixed snapshots are clock samples, even while the world is idle.
        if (rate) m_SendTick = tick;
        else if (++m_SendTick == 0) ++m_SendTick;
        pkt.SetServerTick(m_SendTick, rate);
        pkt.WriteBytes(ser.Data(), ser.Size());
        scene.GetDriver()->Broadcast(pkt, full);
    }
}
