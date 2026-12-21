#pragma once
#include "Core/UUID.h"
#include "Core/Memory/Buffer.h"
#include "NetPacket.h"
#include "NetIdentity.h"
#include "Reflection/BProperty.h"
#include "Reflection/BClass.h"
#include "Networking/NetRepRegistry.h"

#include <unordered_map>
#include <vector>
#include <chrono>

namespace Boon
{
    class NetConnection;
    class NetScene;
    class NetRepCore
    {
    public:
        NetRepCore();

        void ProcessPacket(NetScene& scene, NetPacket& pkt, NetConnection* sender);
        void Update(NetScene& scene);
        void RequestSnapshot() { m_NextSnapshot = {}; }
        void Forget(UUID id) { m_StateCache.erase(id); }

    private:
        struct ReplicatedInstance
        {
            ReplicatedClass* pObject;
            Buffer snapshot;
        };

        struct ReplicationState
        {
            UUID uuid;
            std::unordered_map<const BClass*, ReplicatedInstance> components;
        };

        // Cache: UUID -> state
        std::unordered_map<UUID, ReplicationState> m_StateCache;
        std::chrono::steady_clock::time_point m_NextSnapshot{};
        uint32_t m_SendTick = 0;
        uint32_t m_ReceivedTick = 0;
    };
}
