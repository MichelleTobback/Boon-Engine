#include "Core/RuntimeState.h"

#include <Scene/SceneManager.h>
#include <Scene/SceneSerializer.h>

#include <Asset/Assets.h>

#include <Renderer/SceneRenderer.h>

#include <Core/Application.h>
#include <Core/ServiceLocator.h>
#include <Core/Time.h>

#include <Input/Input.h>

#include <Event/EventBus.h>
#include <Event/WindowEvents.h>
#include <Event/SceneEvents.h>

#include <Networking/NetRepRegistry.h>
#include <Module/ModuleLibrary.h>

#include "Reflection/BClass.h"
#include <iostream>

#include <BoonDebug/Logger.h>

using namespace Boon;

Runtime::RuntimeState::RuntimeState()
{
	
}

Runtime::RuntimeState::~RuntimeState()
{
}

void Runtime::RuntimeState::OnEnter()
{
	EngineContext& ctx = GetContext();

	const RuntimeConfig& config{ Application::Get().GetDescriptor() };
	Window& window{ *ctx.Window };

	AssetLibrary& assetLib = *ctx.AssetLib;
	const std::filesystem::path assetRoot = config.ProjectRoot / "generated/Assets";
	const std::filesystem::path gameRuntimeRoot = assetRoot / "Game";
	const std::filesystem::path engineRuntimeRoot = assetRoot / "Engine";

	assetLib.SetRuntimeAssetRoot(gameRuntimeRoot);
	assetLib.AddRuntimeAssetRoot(engineRuntimeRoot);

	assetLib.LoadManifest(gameRuntimeRoot / "AssetManifest.json");
	assetLib.LoadManifest(engineRuntimeRoot / "AssetManifest.json");

	SceneRendererCreateInfo desc{};
	desc.Width = window.GetWidth();
	desc.Height = window.GetHeight();
	desc.bIsSwapchainTarget = true;
	desc.AssetLib = ctx.AssetLib;
	m_pRenderer = std::make_unique<SceneRenderer>(desc);

	EventBus& eventBus = *ctx.EventBus;
	SceneManager& sceneManager = *ctx.Scenes;
	m_WindowResizeEvent = eventBus.Subscribe<WindowResizeEvent>([this](const WindowResizeEvent& e)
		{
			m_pRenderer->SetViewport(e.Width, e.Height);
		});

	m_SceneChangedEvent = eventBus.Subscribe<SceneChangedEvent>([&sceneManager, this](const SceneChangedEvent& e)
		{
			Scene& scene = sceneManager.GetActiveScene();
			m_pRenderer->SetContext(&scene);
		});

	m_pModuleLib = std::make_unique<ModuleLibrary>(config.ProjectRoot);
	m_pModuleLib->LoadManifest(config.ProjectRoot / "generated" / "ModuleManifest.json");
	ModuleContext module{};
	module.BClasses = &BClassRegistry::Get();
	module.NetReps = &NetRepRegistry::Get();
	module.ServiceRegistry = ServiceLocator::GetRegistry();
	module.EngineContext = &ctx;
	m_pModuleLib->LoadStartupModules(module);

	ctx.Subsystems->InitAll(ctx);

	m_pModuleLib->StartAll(module);

	const auto scenePath = config.AssetsRoot / config.StartupScene;

	BOON_LOG("Startup scene path: {}", scenePath.string());
	BOON_LOG("Scene file exists: {}", std::filesystem::exists(scenePath));


	Scene& scene = sceneManager.CreateScene("Game");
	SceneSerializer serializer(scene);
	serializer.Deserialize(config.AssetsRoot / config.StartupScene);
	m_pRenderer->SetContext(&scene);

	sceneManager.SetActiveScene(scene.GetID(), true);
}

void Runtime::RuntimeState::OnUpdate()
{
	
}

void Runtime::RuntimeState::OnExit()
{
	EngineContext& ctx = GetContext();

	EventBus& eventBus = *ctx.EventBus;
	eventBus.Unsubscribe<WindowResizeEvent>(m_WindowResizeEvent);
	eventBus.Unsubscribe<SceneChangedEvent>(m_SceneChangedEvent);

	SceneManager& sceneManager = *ctx.Scenes;
	sceneManager.UnloadAll();

	ModuleContext module{};
	module.BClasses = &BClassRegistry::Get();
	module.NetReps = &NetRepRegistry::Get();
	module.ServiceRegistry = ServiceLocator::GetRegistry();
	module.EngineContext = &ctx;
	m_pModuleLib->UnloadAll(module);
	m_pModuleLib = nullptr;

	AssetLibrary& assetLib = *ctx.AssetLib;
	assetLib.ClearCache();
	assetLib.ClearRegistry();
}

void Runtime::RuntimeState::OnRender()
{
	m_pRenderer->Render();
}
