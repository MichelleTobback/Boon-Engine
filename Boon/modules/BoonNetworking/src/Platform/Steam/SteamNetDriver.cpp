#include "Platform/Steam/SteamNetDriver.h"
#include "Networking/NetScene.h"

#include "BoonDebug/Logger.h"

#include <steam/steamnetworkingsockets.h>
#include <steam/isteamnetworkingsockets.h>
#include <steam/steamnetworkingtypes.h>

#include <cstring>
#include <chrono>
#include <cstdlib>
#include <algorithm>
#include <cmath>
#include <format>
#include <fstream>
#include <filesystem>

namespace Boon
{
    SteamNetDriver* SteamNetDriver::s_Instance{nullptr};

    // -------------------------------------------------------------------------
    // Constructor / Destructor
    // -------------------------------------------------------------------------

    SteamNetDriver::SteamNetDriver()
    {
        
    }

    SteamNetDriver::~SteamNetDriver()
    {
        Shutdown();
    }

    // -------------------------------------------------------------------------
    // Initialization
    // -------------------------------------------------------------------------

    bool SteamNetDriver::Initialize(const NetworkSettings& settings, EventBus* eventBus)
    {
        if (s_Instance) return false;
        m_Settings = settings;
        if (const char* v = std::getenv("BOON_NET_RTT_MS")) m_Settings.SimulatedRttMs = (uint32_t)std::strtoul(v, nullptr, 10);
        if (const char* v = std::getenv("BOON_NET_JITTER_MS")) m_Settings.SimulatedJitterMs = (uint32_t)std::strtoul(v, nullptr, 10);
        if (const char* v = std::getenv("BOON_NET_LOSS_PERCENT")) m_Settings.SimulatedLossPercent = std::strtof(v, nullptr);
        m_pEventBus = eventBus;

        SteamDatagramErrMsg err;
        if (!GameNetworkingSockets_Init(nullptr, err))
        {
            BOON_LOG_ERROR("Failed to initialize GameNetworkingSockets: {}", err);
            return false;
        }

        m_Interface = SteamNetworkingSockets();
        s_Instance = this;
        m_Settings.SnapshotRateHz = std::min(120u, settings.SnapshotRateHz);
        m_ServerTick = 0;
        m_RemoteTimeMs = m_SnapshotMs = 0;
        m_RttMs = m_In = m_Out = m_Loss = 0;
        m_Baseline = false;
        m_Start = m_LastPump = m_ReportAt = m_MeasureFrom = Clock::now();
        m_BytesIn = m_BytesOut = 0;

        // GNS applies impairment below reliable delivery. Each endpoint adds
        // half the requested round trip, so RPC retransmits are exercised too.
        auto* utils = SteamNetworkingUtils();
        const float jitter = float(std::min(m_Settings.SimulatedJitterMs, 250u));
        const float loss = std::isfinite(m_Settings.SimulatedLossPercent) ?
            std::clamp(m_Settings.SimulatedLossPercent, 0.f, 100.f) : 0.f;
        if (!utils->SetGlobalConfigValueInt32(k_ESteamNetworkingConfig_FakePacketLag_Send, std::min(2000u, m_Settings.SimulatedRttMs) / 2) ||
            !utils->SetGlobalConfigValueFloat(k_ESteamNetworkingConfig_FakePacketLoss_Send, loss) ||
            !utils->SetGlobalConfigValueFloat(k_ESteamNetworkingConfig_FakePacketJitter_Send_Avg, jitter) ||
            !utils->SetGlobalConfigValueFloat(k_ESteamNetworkingConfig_FakePacketJitter_Send_Max, jitter * 3.f) ||
            !utils->SetGlobalConfigValueFloat(k_ESteamNetworkingConfig_FakePacketJitter_Send_Pct, jitter ? 100.f : 0.f))
        {
            BOON_LOG_ERROR("Transport rejected network simulation settings");
            Shutdown();
            return false;
        }

        // Create poll group
        m_PollGroup = m_Interface->CreatePollGroup();
        if (m_PollGroup == k_HSteamNetPollGroup_Invalid)
        {
            BOON_LOG_ERROR("Failed to create poll group");
            Shutdown();
            return false;
        }
        ENetDriverMode mode = m_Settings.NetMode;

        // Start server
        if (mode == ENetDriverMode::DedicatedServer || mode == ENetDriverMode::ListenServer)
        {
            m_LocalConnectionId = 1;

            SteamNetworkingIPAddr addr;
            addr.Clear();
            if (settings.LoopbackOnly) addr.SetIPv4(0x7f000001, settings.Port);
            addr.m_port = m_Settings.Port;

            SteamNetworkingConfigValue_t opt;
            opt.SetPtr(k_ESteamNetworkingConfig_Callback_ConnectionStatusChanged, (void*)SteamNetDriver::StaticOnConnectionStatusChanged);

            m_ListenSocket = m_Interface->CreateListenSocketIP(addr, 1, &opt);
            if (m_ListenSocket == k_HSteamListenSocket_Invalid)
            {
                BOON_LOG_ERROR("Failed to create listen socket");
                Shutdown();
                return false;
            }

            SteamNetworkingIPAddr boundAddr;
            if (m_Interface->GetListenSocketAddress(m_ListenSocket, &boundAddr))
            {
                char buf[SteamNetworkingIPAddr::k_cchMaxString];
                boundAddr.ToString(buf, sizeof(buf), true);
                BOON_LOG("Listen socket bound as {}", std::string(buf));
            }
        }

        if (m_OnStartup) m_OnStartup(this);

        return true;
    }

    // -------------------------------------------------------------------------
    void SteamNetDriver::Shutdown()
    {
        if (s_Instance != this)
            return;

        if (!m_Interface)
            return;

        if (m_OnShutdown) m_OnShutdown(this);

        for (auto& [id, dc] : m_Connections)
        {
            m_Interface->CloseConnection(dc.hConn, 0, "Shutdown", false);
        }
        m_Connections.clear();
        m_ReverseLookup.clear();

        if (m_ListenSocket != k_HSteamListenSocket_Invalid)
        {
            m_Interface->CloseListenSocket(m_ListenSocket);
            m_ListenSocket = k_HSteamListenSocket_Invalid;
        }

        if (m_PollGroup != k_HSteamNetPollGroup_Invalid)
        {
            m_Interface->DestroyPollGroup(m_PollGroup);
            m_PollGroup = k_HSteamNetPollGroup_Invalid;
        }

        if (m_Pending != k_HSteamNetConnection_Invalid)
        {
            m_Interface->CloseConnection(m_Pending, 0, "Cancelled", false);
            m_Pending = k_HSteamNetConnection_Invalid;
        }
        m_EarlyDeltas = 0;
        GameNetworkingSockets_Kill();
        m_Interface = nullptr;
        m_pEventBus = nullptr;

        m_LocalConnectionId = 0;
        s_Instance = nullptr;
        m_Scene = nullptr;

        m_OnStartup = nullptr;
        m_OnConnected = nullptr;
        m_OnDisconnected = nullptr;
        m_OnShutdown = nullptr;
        m_OnPacket = nullptr;
    }

    // -------------------------------------------------------------------------
    void SteamNetDriver::Update()
    {
        if (s_Instance != this)
            return;

        const auto now = Clock::now();
        if (IsServer() && GetSnapshotRate())
        {
            // Fixed wire cadence, independent of render and physics frequency.
            // Skip missed slots during stalls instead of repeating obsolete poses.
            const auto elapsed = std::chrono::duration<double>(now - m_Start).count();
            m_ServerTick = uint32_t(uint64_t(elapsed * GetSnapshotRate()) + 1);
            m_RemoteTimeMs = m_SnapshotMs = elapsed * 1000;
        }
        else if (IsClient() && m_ServerTick)
            m_RemoteTimeMs += std::chrono::duration<double, std::milli>(now - m_LastPump).count();
        m_LastPump = now;
        m_Interface->RunCallbacks();
        ProcessIncomingMessages();
        if (now >= m_ReportAt)
        {
            UpdateConnections();
#ifdef BOON_PLATFORM_WINDOWS
            if (const auto* file = _wgetenv(L"BOON_NET_STATS_PATH"); file && *file)
                std::ofstream(std::filesystem::path(file)) << GetNetworkStatus() << '\n';
#endif
            m_ReportAt = now + std::chrono::milliseconds(250);
        }

        if (m_Scene)
            m_Scene->Update();
    }

    // -------------------------------------------------------------------------
    // Client connect
    // -------------------------------------------------------------------------

    bool SteamNetDriver::Connect(const char* host, uint16_t port)
    {
        SteamNetworkingIPAddr addr;
        std::string ip = host;
        if (ip == "localhost") ip = "127.0.0.1";

        if (!addr.ParseString((ip + ":" + std::to_string(port)).c_str()))
        {
            BOON_LOG_ERROR("Invalid server address: {} : {} ", ip, port);
            return false;
        }

        SteamNetworkingConfigValue_t opt;
        opt.SetPtr(
            k_ESteamNetworkingConfig_Callback_ConnectionStatusChanged,
            (void*)SteamNetDriver::StaticOnConnectionStatusChanged
        );

        HSteamNetConnection hConn = m_Interface->ConnectByIPAddress(addr, 1, &opt);
        if (hConn == k_HSteamNetConnection_Invalid)
        {
            BOON_LOG_ERROR("Failed to connect to server");
            return false;
        }

        m_EarlyDeltas = 0;
        m_Pending = hConn;
        BOON_LOG("Connecting to server at: {} : {} ...", ip, port);
        return true;
    }

    // -------------------------------------------------------------------------
    // Message Processing
    // -------------------------------------------------------------------------

    void SteamNetDriver::ProcessIncomingMessages()
    {
        ISteamNetworkingMessage* msgs[32];

        while (true)
        {
            int msgCount = m_Interface->ReceiveMessagesOnPollGroup(m_PollGroup, msgs, 32);
            if (msgCount == 0)
                break;

            if (msgCount < 0)
            {
                BOON_LOG_ERROR("Error in ReceiveMessagesOnPollGroup");
                break;
            }

            for (int i = 0; i < msgCount; i++)
            {
                ISteamNetworkingMessage* msg = msgs[i];
                HSteamNetConnection hConn = msg->m_conn;

                m_BytesIn += msg->m_cbSize;
                // Wrap in NetPacket
                NetPacket pkt((uint8_t*)msg->m_pData, msg->m_cbSize);

                if (pkt.GetType() == ENetPacketType::AssignID)
                {
                    if (!IsClient() || hConn != m_Pending || pkt.GetSerializer().Size() != sizeof(uint64_t))
                    {
                        msg->Release();
                        continue;
                    }
                    uint64_t connId = pkt.Read<uint64_t>();
                    m_Pending = k_HSteamNetConnection_Invalid;

                    DriverConnection dc;
                    dc.hConn = hConn;
                    dc.conn = std::make_unique<NetConnection>(connId, this);
                    dc.conn->SetState(ENetConnectionState::Connected);

                    m_LocalConnectionId = connId;

                    m_Connections[connId] = std::move(dc);
                    m_ReverseLookup[hConn] = connId;

                    if (m_EarlyDeltas)
                        BOON_LOG("Skipped {} unreliable deltas before assignment of client {}. Using join snapshot.", m_EarlyDeltas, connId);
                    m_EarlyDeltas = 0;
                    BOON_LOG("Client {} Connected to server", connId);

                    if (m_OnConnected)
                        m_OnConnected(m_Connections[connId].conn.get());
                }
                else
                {
                    if (!m_ReverseLookup.count(hConn))
                    {
                        // Unordered deltas can overtake reliable AssignID and the
                        // initial snapshot. Never dispatch or replay them against
                        // an unassigned scene. NetRepCore rebases at join and every 500 ms.
                        if (IsClient() && hConn == m_Pending && hConn != k_HSteamNetConnection_Invalid &&
                            pkt.GetType() == ENetPacketType::Replication && !(msg->m_nFlags & k_nSteamNetworkingSend_Reliable))
                            ++m_EarlyDeltas;
                        else
                            BOON_LOG_ERROR("Message from unknown connection! Handle {} type {}", hConn, int(pkt.GetType()));
                        msg->Release();
                        continue;
                    }

                    if (IsClient() && pkt.GetType() == ENetPacketType::Replication &&
                        !m_Baseline && !(msg->m_nFlags & k_nSteamNetworkingSend_Reliable))
                    {
                        msg->Release();
                        continue;
                    }
                    uint64_t connId = m_ReverseLookup[hConn];
                    NetConnection* conn = m_Connections[connId].conn.get();

                    // A scene change during dispatch may replace the driver's scene.
                    if (auto scene = m_Scene)
                        scene->ProcessPacket(conn, pkt);

                    if (m_OnPacket)
                        m_OnPacket(conn, pkt);
                }

                msg->Release();
            }
        }
    }

    // -------------------------------------------------------------------------
    // Accept new client connection
    // -------------------------------------------------------------------------

    void SteamNetDriver::AcceptConnection(HSteamNetConnection hConn)
    {
        m_Interface->AcceptConnection(hConn);
        m_Interface->SetConnectionPollGroup(hConn, m_PollGroup);
    }

    void SteamNetDriver::OnConnected(HSteamNetConnection hConn)
    {
        // Ensure messages go through the poll group (clients need this!)
        m_Interface->SetConnectionPollGroup(hConn, m_PollGroup);

        if (!IsServer())
            return;

        if (m_Settings.MaxClients && m_Connections.size() >= m_Settings.MaxClients)
        {
            m_Interface->CloseConnection(hConn, 0, "Session full", false);
            return;
        }
        uint64_t connId = ++m_LocalConnectionId;

        DriverConnection dc;
        dc.hConn = hConn;
        dc.conn = std::make_unique<NetConnection>(connId, this);
        dc.conn->SetState(ENetConnectionState::Connected);

        m_Connections[connId] = std::move(dc);
        m_ReverseLookup[hConn] = connId;

        BOON_LOG("Client connected: {}", connId);

        NetPacket assignIdPkt{ ENetPacketType::AssignID };
        assignIdPkt.Write(connId);
        Send(hConn, assignIdPkt);

        if (m_OnConnected)
            m_OnConnected(m_Connections[connId].conn.get());
    }

    void SteamNetDriver::Disconnect()
    {
        if (!IsClient() || !IsRunning()) return;
        const auto it = m_Connections.find(m_LocalConnectionId);
        if (it != m_Connections.end()) OnDisconnected(it->second.hConn);
        else if (m_Pending != k_HSteamNetConnection_Invalid) OnDisconnected(m_Pending);
    }

    void SteamNetDriver::OnDisconnected(HSteamNetConnection hConn)
    {
        if (!m_ReverseLookup.count(hConn) && hConn != m_Pending) return;
        if (m_ReverseLookup.count(hConn))
        {
            uint64_t id = m_ReverseLookup[hConn];
            m_Connections[id].conn->SetState(ENetConnectionState::Disconnected);

            if (m_OnDisconnected)
                m_OnDisconnected(m_Connections[id].conn.get());

            m_Connections.erase(id);
            m_ReverseLookup.erase(hConn);

            if (IsServer())
                BOON_LOG("Client {} disconnected", id);
        }
        if (hConn == m_Pending) m_Pending = k_HSteamNetConnection_Invalid;
        if (IsClient())
        {
            m_LocalConnectionId = 0;
            BOON_LOG("Disconnected from server");
        }

        m_Interface->CloseConnection(hConn, 0, nullptr, false);
    }

    void SteamNetDriver::Send(HSteamNetConnection hConn, NetPacket& pkt, bool reliable)
    {
        const auto result = m_Interface->SendMessageToConnection(
            hConn,
            pkt.RawData(),
            (uint32_t)pkt.RawSize(),
            reliable ? k_nSteamNetworkingSend_Reliable : k_nSteamNetworkingSend_Unreliable,
            nullptr
        );
        if (result == k_EResultOK) m_BytesOut += pkt.RawSize();
    }

    // -------------------------------------------------------------------------
    // Static → Instance callback dispatch
    // -------------------------------------------------------------------------

    void SteamNetDriver::StaticOnConnectionStatusChanged(
        SteamNetConnectionStatusChangedCallback_t* info)
    {
        if (s_Instance) s_Instance->HandleConnectionStatusChanged(info);
    }

    // -------------------------------------------------------------------------

    void SteamNetDriver::HandleConnectionStatusChanged(
        const SteamNetConnectionStatusChangedCallback_t* info)
    {
        HSteamNetConnection hConn = info->m_hConn;

        switch (info->m_info.m_eState)
        {
        case k_ESteamNetworkingConnectionState_Connecting:
        {
            // Accept only inbound connections that arrived on our listen socket
            if (info->m_info.m_hListenSocket != k_HSteamListenSocket_Invalid)
            {
                EResult r = m_Interface->AcceptConnection(hConn);
                if (r != k_EResultOK)
                {
                    BOON_LOG_ERROR("AcceptConnection failed");
                    m_Interface->CloseConnection(hConn, 0, "Accept failed", false);
                    return;
                }

                if (!m_Interface->SetConnectionPollGroup(hConn, m_PollGroup))
                {
                    BOON_LOG_ERROR("SetConnectionPollGroup failed");
                    m_Interface->CloseConnection(hConn, 0, "Poll group failed", false);
                    return;
                }
            }
            break;
        }

        case k_ESteamNetworkingConnectionState_Connected:
            OnConnected(hConn);
            break;

        case k_ESteamNetworkingConnectionState_ClosedByPeer:
        case k_ESteamNetworkingConnectionState_ProblemDetectedLocally:
        case k_ESteamNetworkingConnectionState_Dead:
            OnDisconnected(hConn);
            break;

        default:
            break;
        }
    }

    // -------------------------------------------------------------------------
    // Send & Broadcast
    // -------------------------------------------------------------------------

    void SteamNetDriver::Send(NetConnection* conn, NetPacket& pkt, bool reliable)
    {
        auto it = m_Connections.find(conn->GetId());
        if (it == m_Connections.end())
            return;

        Send(it->second.hConn, pkt, reliable);
    }

    void SteamNetDriver::Broadcast(NetPacket& pkt, bool reliable)
    {
        for (auto& [id, dc] : m_Connections)
        {
            Send(dc.hConn, pkt, reliable);
        }
    }

    void SteamNetDriver::SendToServer(NetPacket& pkt, bool reliable)
    {
        if (!IsClient())
            return;

        auto it = m_Connections.find(m_LocalConnectionId);
        if (it == m_Connections.end())
            return;

        Send(it->second.hConn, pkt, reliable);
    }

    // -------------------------------------------------------------------------
    // Lookup
    // -------------------------------------------------------------------------

    NetConnection* SteamNetDriver::GetConnection(uint64_t id)
    {
        auto it = m_Connections.find(id);
        if (it == m_Connections.end())
            return nullptr;
        return it->second.conn.get();
    }

    void SteamNetDriver::ForeachConnection(const std::function<void(NetConnection*)>& fn)
    {
        for (auto& c : m_Connections)
        {
            fn(c.second.conn.get());
        }
    }

    uint32_t SteamNetDriver::GetConnectionCount() const
    {
        return (uint32_t)m_Connections.size();
    }

    void SteamNetDriver::AcceptSnapshot(uint32_t tick, uint8_t rate)
    {
        const double sample = rate ? (tick - 1) * 1000.0 / rate :
            std::chrono::duration<double, std::milli>(m_LastPump - m_Start).count();
        const double estimate = sample + m_RttMs * .5;
        const double error = estimate - m_RemoteTimeMs;
        if (!m_Baseline || std::abs(error) > 500)
            m_RemoteTimeMs = estimate;
        else
            m_RemoteTimeMs += std::clamp(error * .1, -2., 2.);
        m_SnapshotMs = sample;
        m_ServerTick = tick;
        m_Baseline = true;
    }

    std::string SteamNetDriver::GetNetworkStatus() const
    {
        return std::format("Peers {} | Tick {} | RTT {:.0f} ms | In {:.1f} KB/s | Out {:.1f} KB/s | Loss est. {:.1f}%",
            m_Connections.size(), m_ServerTick, m_RttMs, m_In / 1000.f, m_Out / 1000.f, m_Loss);
    }

    void SteamNetDriver::UpdateConnections()
    {
        const float seconds = std::chrono::duration<float>(m_LastPump - m_MeasureFrom).count();
        if (seconds > .01f)
        {
            m_In = float(m_BytesIn) / seconds;
            m_Out = float(m_BytesOut) / seconds;
            m_BytesIn = m_BytesOut = 0;
            m_MeasureFrom = m_LastPump;
        }
        m_RttMs = m_Loss = 0;
        for (auto& [id, peer] : m_Connections)
        {
            SteamNetConnectionRealTimeStatus_t status{};
            if (m_Interface->GetConnectionRealTimeStatus(peer.hConn, &status, 0, nullptr) != k_EResultOK) continue;
            const float ping = std::max(0.f, float(status.m_nPing));
            peer.conn->SetPing(ping);
            m_RttMs = std::max(m_RttMs, ping);
            if (status.m_flConnectionQualityLocal >= 0)
                m_Loss = std::max(m_Loss, 100.f * (1.f - status.m_flConnectionQualityLocal));
        }
    }

    std::unique_ptr<NetDriver> NetDriver::Create()
    {
        return std::make_unique<SteamNetDriver>();
    }
}
