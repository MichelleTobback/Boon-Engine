#pragma once

#include "Input/InputBinding.h"

#include <string>
#include <unordered_map>
#include <vector>
namespace Boon
{
    struct InputAction
    {
        std::string Name;
        std::vector<InputBinding> Bindings;

        InputAction& AddKeyboard(KeyCode key, InputTrigger trigger = InputTrigger::Pressed);
        InputAction& AddMouse(MouseCode button, InputTrigger trigger = InputTrigger::Pressed);
        InputAction& AddGamepad(GamepadButton button, int controllerIndex = 0, InputTrigger trigger = InputTrigger::Pressed);
        InputAction& AddTouch(Touch::Gesture gesture);
    };

    struct InputAxis1D
    {
        std::string Name;
        std::vector<InputBinding> Bindings;

        InputAxis1D& AddKeyboard(KeyCode key, float value, InputTrigger trigger = InputTrigger::Held);
        InputAxis1D& AddMouse(MouseCode button, float value, InputTrigger trigger = InputTrigger::Held);
        InputAxis1D& AddGamepad(GamepadButton button, float value, int controllerIndex = 0, InputTrigger trigger = InputTrigger::Held);
    };

    struct InputAxis2D
    {
        std::string Name;
        std::vector<InputBinding> Bindings;

        bool Normalize = true;

        InputAxis2D& AddKeyboard(KeyCode key, glm::vec2 value, InputTrigger trigger = InputTrigger::Held);
        InputAxis2D& AddMouseMove();
        InputAxis2D& AddGamepadStick(GamepadAxis axis, int controllerIndex = 0);
        InputAxis2D& AddTouchVirtualJoystick();
        InputAxis2D& AddTouch(Touch::Axis2D axis, int touchIndex = 0);
    };

    class InputActionMap
    {
    public:
        InputAction& AddAction(const std::string& name);
        InputAxis1D& AddAxis1D(const std::string& name);
        InputAxis2D& AddAxis2D(const std::string& name);

        const InputAction* FindAction(const std::string& name) const;
        const InputAxis1D* FindAxis1D(const std::string& name) const;
        const InputAxis2D* FindAxis2D(const std::string& name) const;

    private:
        std::unordered_map<std::string, InputAction> m_Actions;
        std::unordered_map<std::string, InputAxis1D> m_Axes1D;
        std::unordered_map<std::string, InputAxis2D> m_Axes2D;
    };
}