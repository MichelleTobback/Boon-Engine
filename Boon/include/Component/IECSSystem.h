#pragma once
#include <Scene/Scene.h>


namespace Boon
{
    class IECSSystem
    {
    public:
        virtual ~IECSSystem() = default;

        virtual void OnAttach(Scene& scene) {}
        virtual void OnDetach(Scene& scene) {}

        virtual void OnBeginPlay(Scene& scene) {}
        virtual void OnEndPlay(Scene& scene) {}

        virtual void OnUpdate(Scene& scene) {}
        virtual void OnFixedUpdate(Scene& scene) {}
        virtual void OnLateUpdate(Scene& scene) {}
    };
}