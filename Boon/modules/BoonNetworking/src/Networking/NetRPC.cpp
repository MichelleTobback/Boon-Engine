#include "Networking/NetRPC.h"
#include "Networking/NetScene.h"
#include "Networking/NetDriver.h"
#include "Networking/NetIdentity.h"
#include "Networking/NetRepRegistry.h"
#include "Reflection/BFunction.h"
#include "Reflection/BClass.h"

namespace Boon
{
    NetRPC::NetRPC(NetScene* scene)
        : m_Scene(scene)
    {
    }

    // ============================================
    // Write parameter using reflection type
    // ============================================
    static void WriteParam(BinarySerializer& ser, const Variant& v, BTypeId type)
    {
        switch (type)
        {
        case BTypeId::Int:      ser.Write<int>(v.As<int>()); break;
        case BTypeId::Float:    ser.Write<float>(v.As<float>()); break;
        case BTypeId::Bool:     ser.Write<bool>(v.As<bool>()); break;
        case BTypeId::String:   ser.WriteString(v.As<std::string>()); break;
        case BTypeId::Int64:    ser.Write<int64_t>(v.As<int64_t>()); break;

        case BTypeId::Float2:   ser.Write(v.As<glm::vec2>()); break;
        case BTypeId::Float3:   ser.Write(v.As<glm::vec3>()); break;
        case BTypeId::Float4:   ser.Write(v.As<glm::vec4>()); break;

        default: break;
        }
    }

    // ============================================
    // Read parameter using reflection type
    // ============================================
    static bool ReadParam(BinarySerializer& ser, BTypeId type, Variant& out)
    {
        const auto remaining = ser.Size() - ser.GetReadBitPos() / 8;
        auto read = [&]<typename T>()
        {
            if (remaining < sizeof(T))
                return false;
            out = Variant(ser.Read<T>());
            return true;
        };
        switch (type)
        {
        case BTypeId::Int:    return read.operator()<int>();
        case BTypeId::Float:  return read.operator()<float>();
        case BTypeId::Int64:  return read.operator()<int64_t>();
        case BTypeId::Float2: return read.operator()<glm::vec2>();
        case BTypeId::Float3: return read.operator()<glm::vec3>();
        case BTypeId::Float4: return read.operator()<glm::vec4>();
        case BTypeId::Bool:
        {
            if (!remaining) return false;
            auto value = ser.Read<uint8_t>();
            if (value > 1) return false;
            out = Variant(value != 0);
            return true;
        }
        case BTypeId::String:
        {
            if (remaining < sizeof(uint32_t)) return false;
            auto length = ser.Read<uint32_t>();
            if (length > remaining - sizeof(uint32_t)) return false;
            std::string value(length, 0);
            ser.ReadBytes(value.data(), length);
            out = Variant(value);
            return true;
        }
        default: return false;
        }
    }

    // ============================================
    // SEND TO SERVER
    // ============================================
    void NetRPC::CallServer(uint32_t classId, uint32_t fnId, const UUID& uuid, const std::vector<Variant>& args)
    {
        NetPacket pkt(ENetPacketType::RPC);
        auto& ser = pkt.GetSerializer();

        ser.Write<uint32_t>(classId);
        ser.Write<uint32_t>(fnId);
        ser.Write<UUID>(uuid);

        // Arguments
        ser.Write<uint32_t>((uint32_t)args.size());

        const auto& rep = NetRepRegistry::Get().GetClass(classId);
        const BFunction* fn = rep.FindServerRPC(fnId);
        if (!fn || args.size() != fn->params.size() || args.size() > 16) return;

        for (size_t i = 0; i < args.size(); i++)
            WriteParam(ser, args[i], fn->params[i].typeId);

        m_Scene->GetDriver()->SendToServer(pkt);
    }

    // ============================================
    // SEND TO SPECIFIC CLIENT
    // ============================================
    void NetRPC::CallClient(uint64_t clientId, uint32_t classId, uint32_t fnId, const UUID& uuid, const std::vector<Variant>& args)
    {
        NetPacket pkt(ENetPacketType::RPC);
        auto& ser = pkt.GetSerializer();

        ser.Write<uint32_t>(classId);
        ser.Write<uint32_t>(fnId);
        ser.Write<UUID>(uuid);

        ser.Write<uint32_t>((uint32_t)args.size());

        const auto& rep = NetRepRegistry::Get().GetClass(classId);
        const BFunction* fn = rep.FindClientRPC(fnId);
        if (!fn || args.size() != fn->params.size() || args.size() > 16) return;

        for (size_t i = 0; i < args.size(); i++)
            WriteParam(ser, args[i], fn->params[i].typeId);

        if (auto* connection = m_Scene->GetDriver()->GetConnection(clientId))
            m_Scene->GetDriver()->Send(connection, pkt);
    }

    // ============================================
    // RECEIVED RPC (Server OR Client)
    // ============================================
    void NetRPC::Process(const NetPacket& pkt, bool isServerSide, const NetConnection* sender)
    {
        if (!sender || sender->GetState() != ENetConnectionState::Connected ||
            sender->GetDriver() != m_Scene->GetDriver() || !sender->GetId() ||
            isServerSide != m_Scene->GetDriver()->IsServer())
            return;

        auto ser = pkt.GetSerializer();
        if (ser.Size() < sizeof(uint32_t) * 3 + sizeof(UUID))
            return;

        const auto classId = ser.Read<uint32_t>();
        const auto fnId = ser.Read<uint32_t>();
        const auto uuid = ser.Read<UUID>();
        const auto argCount = ser.Read<uint32_t>();
        auto& rep = NetRepRegistry::Get().GetClass(classId);
        const auto* fn = isServerSide ? rep.FindServerRPC(fnId) : rep.FindClientRPC(fnId);
        if (!fn || !fn->thunk || !rep.cls || argCount > 16 || argCount != fn->params.size())
            return;

        GameObject obj = m_Scene->GetGameObjectByUUID(uuid);
        if (!obj.IsValid() || !obj.HasComponentByClass(rep.cls) || !obj.HasComponent<NetIdentity>())
            return;
        const auto& id = obj.GetComponent<NetIdentity>();
        if (id.pScene != m_Scene || (isServerSide &&
            (!id.IsAuthority() || !m_Scene->CanReceiveServerRPC(uuid, sender->GetId()))))
            return;

        Variant args[16];
        for (uint32_t i = 0; i < argCount; ++i)
            if (!ReadParam(ser, fn->params[i].typeId, args[i])) return;
        if (ser.HasRemaining()) return;

        struct RestoreSender
        {
            uint64_t& slot;
            uint64_t previous;
            ~RestoreSender() { slot = previous; }
        } restore{m_SenderConnectionId, m_SenderConnectionId};
        m_SenderConnectionId = sender->GetId();
        fn->thunk(obj.GetComponentByClass(rep.cls), args, argCount);
    }
}
