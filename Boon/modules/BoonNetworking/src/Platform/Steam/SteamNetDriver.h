#pragma once

#include "Networking/NetDriver.h"
#include "Networking/NetPacket.h"
#include "Networking/NetConnection.h"
#include "Networking/NetworkSettings.h"

#include <steam/isteamnetworkingsockets.h>
#include <steam/isteamnetworkingutils.h>

#include <unordered_map>
#include <functional>
#include <chrono>

namespace Boon
{
    class NetScene;

    class SteamNetDriver : public NetDriver
    {
    public:
        SteamNetDriver();
        ~SteamNetDriver();

        // ---------------------------------------------------------
        // Interface Implementation
        // ---------------------------------------------------------
        bool Initialize(const NetworkSettings& settings, EventBus* eventBus) override;
        void Shutdown() override;

        void Update() override;
        void Disconnect() override;

        void Send(NetConnection* conn, NetPacket& pkt, bool reliable = true) override;
        void Broadcast(NetPacket& pkt, bool reliable = true) override;
        virtual void SendToServer(NetPacket& pkt, bool reliable = true) override;

        virtual void BindOnStartupCallback(const NetDriverCallback& fn) override { m_OnStartup = fn; }
        virtual void BindOnShutdownCallback(const NetDriverCallback& fn) override { m_OnShutdown = fn; }
        virtual void BindOnPacketCallback(const PacketCallback& fn) override { m_OnPacket = fn; }
        virtual void BindOnConnectedCallback(const ConnectionCallback& fn) override { m_OnConnected = fn; }
        virtual void BindOnDisconnectedCallback(const ConnectionCallback& fn) override { m_OnDisconnected = fn; }

        void BindScene(const std::shared_ptr<NetScene>& scene) override { m_Scene = scene; }

        NetConnection* GetConnection(uint64_t id) override;
        virtual void ForeachConnection(const std::function<void(NetConnection*)>& fn) override;
        virtual uint32_t GetConnectionCount() const override;

        inline virtual bool IsStandalone() const override { return m_Settings.NetMode == ENetDriverMode::Standalone; }
        inline virtual bool IsClient() const override { return m_Settings.NetMode == ENetDriverMode::Client; }
        inline virtual bool IsServer() const override { return m_Settings.NetMode == ENetDriverMode::DedicatedServer || m_Settings.NetMode == ENetDriverMode::ListenServer; }

        inline virtual EventBus& GetEventBus() { return *m_pEventBus; }

        ENetDriverMode GetMode() const override { return m_Settings.NetMode; }
        uint64_t GetLocalConnectionId() const override { return IsServer() ? 1 : m_LocalConnectionId; }

        const NetworkSettings& GetSettings() const { return m_Settings; }

        // Client connect
        virtual bool Connect(const char* host, uint16_t port) override;

        virtual bool IsRunning() const override { return s_Instance == this; }
        uint32_t GetServerTick() const override { return m_ServerTick; }
        uint8_t GetSnapshotRate() const override { return uint8_t(m_Settings.SnapshotRateHz); }
        double GetSnapshotTimeMs() const override { return m_SnapshotMs; }
        double GetSmoothedRemoteTimeMs() const override { return m_RemoteTimeMs; }
        float GetRoundTripTimeMs() const override { return m_RttMs; }
        void AcceptSnapshot(uint32_t tick, uint8_t rate) override;
        std::string GetNetworkStatus() const override;

        // ---------------------------------------------------------
        // Callback Dispatchers (Static entrypoint → instance)
        // ---------------------------------------------------------
        static void StaticOnConnectionStatusChanged(SteamNetConnectionStatusChangedCallback_t* info);
        void HandleConnectionStatusChanged(const SteamNetConnectionStatusChangedCallback_t* info);

    private:
        NetworkSettings m_Settings{};
        EventBus* m_pEventBus = nullptr;

        // ---------------------------------------------------------
        // Steam Networking Handles
        // ---------------------------------------------------------
        ISteamNetworkingSockets* m_Interface = nullptr;
        HSteamNetConnection m_Pending = k_HSteamNetConnection_Invalid;
        uint32_t m_EarlyDeltas = 0;
        HSteamListenSocket m_ListenSocket = k_HSteamListenSocket_Invalid;
        HSteamNetPollGroup m_PollGroup = k_HSteamNetPollGroup_Invalid;
        static SteamNetDriver* s_Instance;

        // ---------------------------------------------------------
        // Driver state
        // ---------------------------------------------------------
        std::shared_ptr<NetScene> m_Scene = nullptr;

        uint64_t m_LocalConnectionId = 0;
        using Clock = std::chrono::steady_clock;
        Clock::time_point m_Start{}, m_LastPump{}, m_ReportAt{};
        uint32_t m_ServerTick = 0;
        double m_SnapshotMs = 0, m_RemoteTimeMs = 0;
        float m_RttMs = 0, m_In = 0, m_Out = 0, m_Loss = 0;
        Clock::time_point m_MeasureFrom{};
        uint64_t m_BytesIn = 0, m_BytesOut = 0;
        bool m_Baseline = false;

        // ---------------------------------------------------------
        // Connections
        // ---------------------------------------------------------
        struct DriverConnection
        {
            HSteamNetConnection hConn = k_HSteamNetConnection_Invalid;
            std::unique_ptr<NetConnection> conn;
        };

        std::unordered_map<uint64_t, DriverConnection> m_Connections;
        std::unordered_map<HSteamNetConnection, uint64_t> m_ReverseLookup;

        // ---------------------------------------------------------
        // Callbacks
        // ---------------------------------------------------------
        PacketCallback m_OnPacket;
        ConnectionCallback m_OnConnected;
        ConnectionCallback m_OnDisconnected;
        NetDriverCallback m_OnStartup;
        NetDriverCallback m_OnShutdown;

        // ---------------------------------------------------------
        // Helpers
        // ---------------------------------------------------------
        void ProcessIncomingMessages();
        void AcceptConnection(HSteamNetConnection hConn);
        void OnConnected(HSteamNetConnection hConn);
        void OnDisconnected(HSteamNetConnection hConn);

        void Send(HSteamNetConnection hConn, NetPacket& pkt, bool reliable = true);
        void UpdateConnections();
    };
}
