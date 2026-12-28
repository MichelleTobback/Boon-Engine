#include "Networking/NetworkingSubsystem.h"
#include "Core/EngineContext.h"
#include "Scene/SceneManager.h"
#include "Event/EventBus.h"
#include "Networking/Events/NetConnectionEvent.h"
#include "Networking/NetScene.h"

#include "BoonDebug/Logger.h"

using namespace Boon;

void NetworkingSubsystem::OnInit(EngineContext& ctx)
{
    BOON_LOG("NetworkingSubsystem::OnInit");

    if (m_Driver)
        return;

    m_Driver = std::move(NetDriver::Create());
    m_pEngineContext = &ctx;
}

void NetworkingSubsystem::OnShutdown(EngineContext&)
{
    BOON_LOG("NetworkingSubsystem::OnShutdown");
    StopNetwork();

    m_Driver.reset();

    m_pEngineContext = nullptr;
}

void NetworkingSubsystem::StartNetwork(NetworkSettings settings, EngineContext& ctx)
{
    if (!m_Driver)
    {
        BOON_LOG("Driver not initialized!");
        return;
    }

    if (m_Driver->IsRunning())
        return;

    m_Settings = settings;
    if (!m_Driver->Initialize(settings, ctx.EventBus))
        return;

	if (!m_Driver->IsStandalone())
	{
		m_Driver->BindOnConnectedCallback([this](NetConnection* pConnection) {OnConnected(pConnection); });
		m_Driver->BindOnDisconnectedCallback([this](NetConnection* pConnection) {OnDisconnected(pConnection); });
		m_Driver->BindOnPacketCallback([this](NetConnection* pConnection, NetPacket& packet) { OnPacketReceived(pConnection, packet); });

        auto createNetScene = [this](Scene& scene)
        {
            m_Driver->BindScene(nullptr);
            auto netScene = std::make_shared<NetScene>(&scene, m_Driver.get(), m_pEngineContext->Scenes);
            m_NetScene = netScene;
            m_Driver->BindScene(netScene);
        };

        m_BindNetSceneHandle = ctx.Scenes->BindOnSceneChanged(createNetScene);
        if (ctx.Scenes->HasActiveScene())
            createNetScene(ctx.Scenes->GetActiveScene());

        if (m_Driver->IsClient() && !m_Driver->Connect(m_Settings.Ip.c_str(), m_Settings.Port))
            StopNetwork();
	}
}

void NetworkingSubsystem::StopNetwork()
{
    if (m_BindNetSceneHandle.IsValid())
    {
        m_pEngineContext->Scenes->UnbindOnSceneChanged(m_BindNetSceneHandle);
        m_BindNetSceneHandle = {};
    }

    m_NetScene.reset();

    if (m_Driver && m_Driver->IsRunning())
        m_Driver->Shutdown();
}

void NetworkingSubsystem::Update(EngineContext& ctx)
{
    if (m_Driver && m_Driver->IsRunning())
        m_Driver->Update();
}

void NetworkingSubsystem::OnConnected(NetConnection* pConnection)
{
    // The driver pumps connections on the scene thread. Finish the baseline
    // before handlers can spawn new entities for this connection.
    if (auto scene = m_NetScene.lock())
        scene->InitClientScene(pConnection);
    m_pEngineContext->EventBus->Dispatch(NetConnectionEvent(pConnection->GetId(), ENetConnectionState::Connected));
}

void NetworkingSubsystem::OnDisconnected(NetConnection* pConnection)
{
	if (auto scene = m_NetScene.lock())
		scene->OnConnectionLost(pConnection->GetId());
	m_pEngineContext->EventBus->Dispatch(Boon::NetConnectionEvent(pConnection->GetId(), Boon::ENetConnectionState::Disconnected));
}

void NetworkingSubsystem::OnPacketReceived(NetConnection* pConnection, NetPacket& packet)
{

}
