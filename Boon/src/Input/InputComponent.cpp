#include "Input/InputComponent.h"

#include <glm/geometric.hpp>

using namespace Boon;

namespace
{
    static GamepadButtonCode ToGamepadButtonCode(GamepadButton button)
    {
        switch (button)
        {
        case GamepadButton::South:         return Gamepad::ButtonA;
        case GamepadButton::East:          return Gamepad::ButtonB;
        case GamepadButton::West:          return Gamepad::ButtonX;
        case GamepadButton::North:         return Gamepad::ButtonY;
        case GamepadButton::LeftShoulder:  return Gamepad::ButtonLeftBumper;
        case GamepadButton::RightShoulder: return Gamepad::ButtonRightBumper;
        case GamepadButton::Start:         return Gamepad::ButtonStart;
        case GamepadButton::Select:        return Gamepad::ButtonBack;
        }

        return Gamepad::ButtonA;
    }

    struct GamepadAxisPair
    {
        GamepadAxisCode X;
        GamepadAxisCode Y;
    };

    static GamepadAxisPair ToGamepadAxisPair(GamepadAxis axis)
    {
        switch (axis)
        {
        case GamepadAxis::LeftStick:
            return { Gamepad::AxisLeftX, Gamepad::AxisLeftY };

        case GamepadAxis::RightStick:
            return { Gamepad::AxisRightX, Gamepad::AxisRightY };
        }

        return { Gamepad::AxisLeftX, Gamepad::AxisLeftY };
    }
}

void InputComponent::BindAction(const std::string& name, ActionDelegate callback)
{
    m_ActionDelegates[name].push_back(std::move(callback));
}

void InputComponent::BindAxis1D(const std::string& name, Axis1DDelegate callback)
{
    m_Axis1DDelegates[name].push_back(std::move(callback));
}

void InputComponent::BindAxis2D(const std::string& name, Axis2DDelegate callback)
{
    m_Axis2DDelegates[name].push_back(std::move(callback));
}

void InputComponent::Update(Input& input)
{
    for (auto& [name, callbacks] : m_ActionDelegates)
    {
        const InputAction* action = ActionMap.FindAction(name);
        if (!action)
            continue;

        bool triggered = false;

        for (const InputBinding& binding : action->Bindings)
        {
            if (IsBindingTriggered(input, binding))
            {
                triggered = true;
                break;
            }
        }

        if (!triggered)
            continue;

        for (auto& callback : callbacks)
            callback();
    }

    for (auto& [name, callbacks] : m_Axis1DDelegates)
    {
        const InputAxis1D* axis = ActionMap.FindAxis1D(name);
        if (!axis)
            continue;

        float value = 0.0f;

        for (const InputBinding& binding : axis->Bindings)
            value += ReadAxis1D(input, binding);

        for (auto& callback : callbacks)
            callback(value);
    }

    for (auto& [name, callbacks] : m_Axis2DDelegates)
    {
        const InputAxis2D* axis = ActionMap.FindAxis2D(name);
        if (!axis)
            continue;

        glm::vec2 value{ 0.0f };

        for (const InputBinding& binding : axis->Bindings)
            value += ReadAxis2D(input, binding);

        if (axis->Normalize && glm::length(value) > 1.0f)
            value = glm::normalize(value);

        for (auto& callback : callbacks)
            callback(value);
    }
}

bool InputComponent::IsBindingTriggered(Input& input, const InputBinding& binding) const
{
    switch (binding.Device)
    {
    case InputBindingDevice::Keyboard:
        return input.IsKeyTriggered(binding.KeyboardKey, binding.Trigger);

    case InputBindingDevice::MouseButton:
        return input.IsMouseTriggered(binding.Mouse, binding.Trigger);

    case InputBindingDevice::GamepadButton:
        return input.IsControllerButtonTriggered(
            binding.ControllerIndex,
            ToGamepadButtonCode(binding.Gamepad),
            binding.Trigger);

    case InputBindingDevice::TouchGesture:
    {
        switch (binding.Touch)
        {
        case Touch::Gesture::Tap:
            return input.IsTouchPressed(0);

        case Touch::Gesture::LongPress:
            return input.IsTouchHeld(0);

        case Touch::Gesture::Swipe:
        {
            if (!input.IsTouchHeld(0))
                return false;

            const auto touch = input.GetTouch(0);

            constexpr float swipeThreshold = 12.0f;

            return std::abs(touch.DeltaX) > swipeThreshold ||
                std::abs(touch.DeltaY) > swipeThreshold;
        }

        case Touch::Gesture::DoubleTap:
            return false;

        default:
            return false;
        }
    }

    default:
        return false;
    }
}

float InputComponent::ReadAxis1D(Input& input, const InputBinding& binding) const
{
    if (IsBindingTriggered(input, binding))
        return binding.ScalarValue;

    return 0.0f;
}

glm::vec2 InputComponent::ReadAxis2D(Input& input, const InputBinding& binding) const
{
    switch (binding.Device)
    {
    case InputBindingDevice::Keyboard:
    case InputBindingDevice::MouseButton:
    case InputBindingDevice::GamepadButton:
    case InputBindingDevice::TouchGesture:
    {
        if (IsBindingTriggered(input, binding))
            return binding.AxisValue;

        return {};
    }

    case InputBindingDevice::MouseMove:
        return input.GetMouseDelta();

    case InputBindingDevice::GamepadAxis2D:
    {
        const GamepadAxisPair axes =
            ToGamepadAxisPair(binding.GamepadAxisValue);

        return {
            input.GetControllerAxis(binding.ControllerIndex, axes.X),
            -input.GetControllerAxis(binding.ControllerIndex, axes.Y)
        };
    }

    case InputBindingDevice::TouchAxis2D:
    {
        switch (binding.TouchAxis)
        {
        case Touch::Axis2D::VirtualJoystick:
        {
            return input.GetTouchVirtualJoystick(binding.TouchIndex);
        }

        case Touch::Axis2D::Position:
        {
            if (!input.IsTouchHeld(binding.TouchIndex))
                return {};

            const auto touch = input.GetTouch(binding.TouchIndex);

            return {
                static_cast<float>(touch.X),
                static_cast<float>(touch.Y)
            };
        }

        case Touch::Axis2D::Swipe:
        {
            if (!input.IsTouchHeld(binding.TouchIndex))
                return {};

            const auto touch = input.GetTouch(binding.TouchIndex);

            return {
                static_cast<float>(touch.DeltaX),
                static_cast<float>(touch.DeltaY)
            };
        }

        default:
            return {};
        }
    }

    default:
        return {};
    }
}