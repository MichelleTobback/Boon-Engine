#pragma once
#include <Component/IECSSystem.h>
#include <Input/InputSystem.h>
#include <Core/ServiceLocator.h>
#include <Input/InputComponent.h>
#include <Core/EngineContext.h>

namespace Boon
{
    class InputSystem final : public IECSSystem
    {
    public:
        void OnUpdate(Scene& scene) override
        {
            Input& input = *scene.GetEngineContext().Input;

            auto view = scene.GetRegistry().view<InputComponent>();

            for (auto entity : view)
            {
                InputComponent& inputComponent = view.get<InputComponent>(entity);
                inputComponent.Update(input);
            }
        }
    };
}