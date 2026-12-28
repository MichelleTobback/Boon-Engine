#include "Core/Application.h"
#include "Core/AppStateMachine.h"
#include "Core/Time.h"
#include "Core/ServiceLocator.h"
#include <Core/SubsystemRegistry.h>

#include "Asset/AssetLibrary.h"

#include "Event/EventBus.h"

#include "Input/Input.h"

#include "Renderer/Renderer.h"

#include "Scene/SceneManager.h"

#include "Module/StaticModules.h"

#include "BoonDebug/Logger.h"

#include <Reflection/BClassBase.h>
#include <Reflection/BClass.h>
#include <Networking/NetRepRegistry.h>

#if defined(BOON_PLATFORM_WEB)
	#include <emscripten.h>
#endif

//temp
#include "Input/InputSystem.h"

Boon::Application* Boon::Application::s_pInstance{ nullptr };

Boon::Application::Application(const RuntimeConfig& desc)
	: m_Desc{desc}
	, m_pStateMachine{std::make_unique<AppStateMachine>()}
{
	s_pInstance = this;
}

Boon::Application::~Application()
{
	s_pInstance = nullptr;
}

void Boon::Application::Run(std::shared_ptr<AppState>&& pState)
{
	Initialize(std::move(pState));

#if defined(BOON_PLATFORM_WEB)
	emscripten_set_main_loop_arg(
		[](void* app)
		{
			static_cast<Application*>(app)->Tick();
		},
		this,
		0,
		true
	);
#else
	while (!m_bShouldQuit)
	{
		Tick();
	}

	Shutdown();
#endif
}

void Boon::Application::Initialize(std::shared_ptr<AppState>&& pState)
{
	m_pInput = std::make_unique<Input>();
	m_pEventBus = std::make_unique<EventBus>();
	m_pTime = std::make_unique<Time>();
	m_pSubsystems = std::make_unique<SubsystemRegistry>();

	Window::WindowDesc windowDesc{};
	windowDesc.name = m_Desc.Window.Title;
	windowDesc.width = m_Desc.Window.Width;
	windowDesc.height = m_Desc.Window.Height;
	windowDesc.pEventBus = m_pEventBus.get();
	windowDesc.pInput = m_pInput.get();
	windowDesc.icon = m_Desc.EngineRoot / "Assets/Resources/BoonEngine.png";

	uint32_t windowFlags = (uint32_t)windowDesc.flags;
	if (m_Desc.Render.bVSync)
		windowFlags |= (uint32_t)Window::WinConfigFlag::Vsync;
	if (m_Desc.Window.bBorderless)
		windowFlags |= (uint32_t)Window::WinConfigFlag::Borderless;
	if (m_Desc.Window.bFullscreen)
		windowFlags |= (uint32_t)Window::WinConfigFlag::FullScreen;
	if (m_Desc.Window.bResizable)
		windowFlags |= (uint32_t)Window::WinConfigFlag::Resizable;

	windowDesc.flags = (Window::WinConfigFlag)windowFlags;
	m_pWindow = std::make_unique<Window>(windowDesc);
	Renderer::Init();

	m_pServiceRegistry = std::make_unique<ServiceRegistry>();
	m_pClsRegistry = std::make_unique<BClassRegistry>();
	m_pNetRepRegistry = std::make_unique<NetRepRegistry>();

	Boon::ServiceLocator::SetRegistry(m_pServiceRegistry.get());
	Boon::BClassRegistry::SetRegistry(m_pClsRegistry.get());
	Boon::NetRepRegistry::SetRegistry(m_pNetRepRegistry.get());

	BOON_REGISTER_FN(BClassRegistry::Get(), NetRepRegistry::Get());

	m_pAssets = std::make_unique<AssetLibrary>(m_Desc.AssetsRoot);
	m_pAssets->LoadManifest("AssetManifest.json");
	ServiceLocator::Register<AssetRefResolver::ResolveFn>() =
		[library = m_pAssets.get()](AssetHandle handle, AssetType type) {
			return library->ResolveUntyped(handle, type);
		};
	m_pScenes = std::make_unique<SceneManager>(&m_Context);

	m_pScenes->AddSystem<InputSystem>();

	m_Context.AssetLib = m_pAssets.get();
	m_Context.Input = m_pInput.get();
	m_Context.Scenes = m_pScenes.get();
	m_Context.EventBus = m_pEventBus.get();
	m_Context.Window = m_pWindow.get();
	m_Context.Time = m_pTime.get();
	m_Context.ProjectConfig = &m_Desc;
	m_Context.Subsystems = m_pSubsystems.get();

	BOON_INIT_LOGGER();

	m_ModuleContext.BClasses = m_pClsRegistry.get();
	m_ModuleContext.NetReps = m_pNetRepRegistry.get();
	m_ModuleContext.ServiceRegistry = m_pServiceRegistry.get();
	m_ModuleContext.EngineContext = &m_Context;
	RegisterStaticModules(m_ModuleContext);
	    
	m_pSubsystems->InitAll(m_Context);

	StartStaticModules(m_ModuleContext);

	m_pStateMachine->PushState(std::move(pState), m_Context);
	pState = nullptr;

	m_pTime->Start();
}

void Boon::Application::Tick()
{
	Time& time{ *m_pTime };
	time.Step();

	m_pInput->BeginFrame();

	if (m_pWindow->Update())
	{
		m_bShouldQuit = true;

#ifdef __EMSCRIPTEN__
		emscripten_cancel_main_loop();
		Shutdown();
#endif

		return;
	}

	m_pInput->Update(time.GetDeltaTime());
	m_pSubsystems->UpdateAll(m_Context);
	m_pScenes->Update();
	m_pStateMachine->Update();

	while (time.FixedStep())
	{
		m_pScenes->FixedUpdate();

	}
	m_pStateMachine->Render();

	m_pWindow->Present();

	time.Wait();

	m_pScenes->EndUpdate();
	m_pStateMachine->EndUpdate(m_Context);
}

void Boon::Application::Shutdown()
{
	StopStaticModules(m_ModuleContext);

	m_pSubsystems->ShutdownAll(m_Context);
	m_pScenes->Shutdown();
	m_pStateMachine->Shutdown();

	UnregisterStaticModules(m_ModuleContext);

	ServiceLocator::Shutdown();
	Renderer::Shutdown();
	m_pWindow->Destroy();
}
