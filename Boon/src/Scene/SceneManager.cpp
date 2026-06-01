#include "Scene/SceneManager.h"

#include "Event/EventBus.h"
#include "Core/EngineContext.h"
#include "Event/SceneEvents.h"
namespace Boon
{
    SceneManager::SceneManager(EngineContext* pEngineContext)
        : m_pEngineContext{ pEngineContext }
    {

    }

    void SceneManager::Shutdown()
    {
        m_Scenes.clear();
        m_ActiveScene = UUID::Null;
    }

    Scene& SceneManager::CreateScene(const std::string& name)
    {
        auto scene = std::unique_ptr<Scene>(new Scene(name, m_pEngineContext));

        scene->m_fnIsLoaded = std::bind(&SceneManager::IsLoaded, this, std::placeholders::_1);

        SceneID id = scene->GetID();
        m_Scenes[id] = std::move(scene);

        if (m_ActiveScene == UUID::Null)
            m_ActiveScene = id;

        return *m_Scenes[id];
    }

    void SceneManager::UnloadScene(SceneID id)
    {
        if (m_ActiveScene == id)
            m_ActiveScene = UUID::Null;

        m_Scenes.erase(id);
    }

    void SceneManager::UnloadAll()
    {
        m_ActiveScene = UUID::Null;
        m_Scenes.clear();
    }

    void SceneManager::ReloadScene(SceneID id)
    {
        if (!IsLoaded(id))
            return;

        bool wasActive = (id == m_ActiveScene);

        UnloadScene(id);

        Scene& scene = CreateScene("");

        if (wasActive)
            SetActiveScene(scene.GetID());
    }

    void SceneManager::SetActiveScene(SceneID id, bool setActive)
    {
        if (HasActiveScene() && GetActiveScene().m_Running)
            GetActiveScene().Sleep();

        m_ActiveScene = id;

        m_pEngineContext->EventBus->Post(SceneChangedEvent(id));

        m_OnSceneChanged.Invoke(GetActiveScene());

        if (setActive && HasActiveScene())
            GetActiveScene().Awake();
    }

    Scene& SceneManager::GetActiveScene()
    {
        return *m_Scenes.at(m_ActiveScene);
    }

    std::vector<Scene*> SceneManager::GetLoadedScenes()
    {
        std::vector<Scene*> result;
        for (auto& [id, ptr] : m_Scenes)
            result.push_back(ptr.get());
        return result;
    }

    void SceneManager::Update()
    {
        for (auto& [id, scene] : m_Scenes)
            scene->Update();

        UpdateSystems();
    }

    void SceneManager::FixedUpdate()
    {
        FixedUpdateSystems();

        GetActiveScene().FixedUpdate();
    }

    void SceneManager::EndUpdate()
    {
        GetActiveScene().LateUpdate();
        LateUpdateSystems();

        GetActiveScene().EndUpdate();
    }

    void SceneManager::UpdateSystems()
    {
        for (auto& system : m_Systems)
            system->OnUpdate(GetActiveScene());
    }

    void SceneManager::LateUpdateSystems()
    {
        for (auto& system : m_Systems)
            system->OnLateUpdate(GetActiveScene());
    }

    void SceneManager::FixedUpdateSystems()
    {
        for (auto& system : m_Systems)
            system->OnFixedUpdate(GetActiveScene());
    }
}