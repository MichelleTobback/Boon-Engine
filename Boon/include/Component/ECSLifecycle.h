#pragma once
#include "Reflection/BClass.h"
#include "Reflection/ECSLifecycleDetection.h"
#include "Scene/Scene.h"
#include <unordered_map>

namespace Boon
{
    template<typename T>
    struct ECSLifecycleCallbacks
    {
        static std::function<void(Scene&)> awake;
        static std::function<void(Scene&)> onEndPlay;
        static std::function<void(Scene&)> update;
        static std::function<void(Scene&)> fixedUpdate;
        static std::function<void(Scene&)> lateUpdate;
        static std::function<void(GameObject&, GameObject&)> onBeginOverlap;
        static std::function<void(GameObject&, GameObject&)> onEndOverlap;

        static void Init()
        {
            if constexpr (has_awake<T>::value)
            {
                awake = [](Scene& scene)
                    {
                        auto view = scene.GetRegistry().view<T>();
                        for (auto entity : view)
                        {
                            auto& comp = scene.GetRegistry().get<T>(entity);
                            comp.Awake(GameObject(entity, &scene));
                        }
                    };
            }

            if constexpr (has_onendplay<T>::value)
            {
                onEndPlay = [](Scene& scene)
                    {
                        auto view = scene.GetRegistry().view<T>();
                        for (auto entity : view)
                        {
                            auto& comp = scene.GetRegistry().get<T>(entity);
                            comp.OnEndPlay(GameObject(entity, &scene));
                        }
                    };
            }

            if constexpr (has_update<T>::value)
                update = [](Scene& scene)
                {
                    auto view = scene.GetRegistry().view<T>();
                    for (auto entity : view)
                    {
                        auto& comp = scene.GetRegistry().get<T>(entity);
                        comp.Update(GameObject(entity, &scene));
                    }
                };

            if constexpr (has_fixedupdate<T>::value)
                fixedUpdate = [](Scene& scene)
                {
                    auto view = scene.GetRegistry().view<T>();
                    for (auto entity : view)
                    {
                        auto& comp = scene.GetRegistry().get<T>(entity);
                        comp.FixedUpdate(GameObject(entity, &scene));
                    }
                };

            if constexpr (has_lateupdate<T>::value)
                lateUpdate = [](Scene& scene)
                {
                    auto view = scene.GetRegistry().view<T>();
                    for (auto entity : view)
                    {
                        auto& comp = scene.GetRegistry().get<T>(entity);
                        comp.LateUpdate(GameObject(entity, &scene));
                    }
                };

            if constexpr (has_onbeginoverlap<T>::value)
                onBeginOverlap = [](GameObject& overlapped, GameObject& other)
                {
                    if (overlapped.HasComponent<T>())
                        overlapped.GetComponent<T>().OnBeginOverlap(overlapped, other);
                };

            if constexpr (has_onendoverlap<T>::value)
                onEndOverlap = [](GameObject& overlapped, GameObject& other)
                {
                    if (overlapped.HasComponent<T>())
                        overlapped.GetComponent<T>().OnEndOverlap(overlapped, other);
                };
        }
    };

    template<typename T> std::function<void(Scene&)> ECSLifecycleCallbacks<T>::awake;
    template<typename T> std::function<void(Scene&)> ECSLifecycleCallbacks<T>::onEndPlay;
    template<typename T> std::function<void(Scene&)> ECSLifecycleCallbacks<T>::update;
    template<typename T> std::function<void(Scene&)> ECSLifecycleCallbacks<T>::fixedUpdate;
    template<typename T> std::function<void(Scene&)> ECSLifecycleCallbacks<T>::lateUpdate;
    template<typename T> std::function<void(GameObject&, GameObject&)> ECSLifecycleCallbacks<T>::onBeginOverlap;
    template<typename T> std::function<void(GameObject&, GameObject&)> ECSLifecycleCallbacks<T>::onEndOverlap;


    struct ECSLifecycleSystem
    {
        Scene& scene;

        struct Callbacks
        {
            std::function<void(Scene&)> awake;
            std::function<void(Scene&)> onEndPlay;
            std::function<void(Scene&)> update;
            std::function<void(Scene&)> fixedUpdate;
            std::function<void(Scene&)> lateUpdate;
            std::function<void(GameObject&, GameObject&)> onBeginOverlap;
            std::function<void(GameObject&, GameObject&)> onEndOverlap;
        };

        std::unordered_map<std::type_index, Callbacks> map;
        Delegate<void(BClass&)>::Handle SceneListenerHandle;

        ECSLifecycleSystem(Scene& s) : scene(s)
        {
            BClassRegistry::Get().ForEach([this](BClass& cls)
                {
                    if (cls.registerLifecycle)
                        cls.registerLifecycle(*this);
                });

            SceneListenerHandle = BClassRegistry::Get().GetListeners().Bind([this](BClass& cls)
                {
                    if (cls.registerLifecycle)
                        cls.registerLifecycle(*this);
                });
        }

        ~ECSLifecycleSystem()
        {
            BClassRegistry::Get().GetListeners().Unbind(SceneListenerHandle);
        }

        template<typename T>
        void RegisterType()
        {
            if (map.find(typeid(T)) != map.end())
                return;

            ECSLifecycleCallbacks<T>::Init();

            Callbacks cb;
            cb.awake = ECSLifecycleCallbacks<T>::awake;
            cb.onEndPlay = ECSLifecycleCallbacks<T>::onEndPlay;
            cb.update = ECSLifecycleCallbacks<T>::update;
            cb.fixedUpdate = ECSLifecycleCallbacks<T>::fixedUpdate;
            cb.lateUpdate = ECSLifecycleCallbacks<T>::lateUpdate;
            cb.onBeginOverlap = ECSLifecycleCallbacks<T>::onBeginOverlap;
            cb.onEndOverlap = ECSLifecycleCallbacks<T>::onEndOverlap;

            map.emplace(typeid(T), cb);
        }

        template<typename T>
        void UnregisterType()
        {
            auto& type = typeid(T);

            if (!map.contains(type))
                return;

            if (scene.IsRunning() && map[type].onEndPlay)
                map[type].onEndPlay(scene);

            map.erase(type);
        }

        template<typename T>
        void AwakeComponent(GameObject owner)
        {
            auto it = map.find(typeid(T));
            if (it == map.end())
                return;

            //it->second.awakeComponent(owner);
        }

        void AwakeAll() { for (auto& [_, cb] : map) if (cb.awake)      cb.awake(scene); }
        void OnEndPlayAll() { for (auto& [_, cb] : map) if (cb.onEndPlay)      cb.onEndPlay(scene); }
        void UpdateAll() { for (auto& [_, cb] : map) if (cb.update)      cb.update(scene); }
        void FixedUpdateAll() { for (auto& [_, cb] : map) if (cb.fixedUpdate) cb.fixedUpdate(scene); }
        void LateUpdateAll() { for (auto& [_, cb] : map) if (cb.lateUpdate)  cb.lateUpdate(scene); }
        void BeginOverlap(GameObject overlapped, GameObject other) 
        { 
            for (auto& [_, cb] : map) if (cb.onBeginOverlap) 
                cb.onBeginOverlap(overlapped, other); 
        }
        void EndOverlap(GameObject overlapped, GameObject other)
        {
            for (auto& [_, cb] : map) if (cb.onEndOverlap) 
                cb.onEndOverlap(overlapped, other);
        }
    };
}
