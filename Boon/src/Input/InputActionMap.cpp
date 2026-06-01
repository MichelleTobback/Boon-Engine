#include "Input/InputActionMap.h"

using namespace Boon;

InputAction& InputAction::AddKeyboard(KeyCode key, InputTrigger trigger)
{
    InputBinding binding;
    binding.Device = InputBindingDevice::Keyboard;
    binding.KeyboardKey = key;
    binding.Trigger = trigger;

    Bindings.push_back(binding);
    return *this;
}

InputAction& InputAction::AddMouse(MouseCode button, InputTrigger trigger)
{
    InputBinding binding;
    binding.Device = InputBindingDevice::MouseButton;
    binding.Mouse = button;
    binding.Trigger = trigger;

    Bindings.push_back(binding);
    return *this;
}

InputAction& InputAction::AddGamepad(GamepadButton button, int controllerIndex, InputTrigger trigger)
{
    InputBinding binding;
    binding.Device = InputBindingDevice::GamepadButton;
    binding.Gamepad = button;
    binding.ControllerIndex = controllerIndex;
    binding.Trigger = trigger;

    Bindings.push_back(binding);
    return *this;
}

InputAction& InputAction::AddTouch(Touch::Gesture gesture)
{
    InputBinding binding;
    binding.Device = InputBindingDevice::TouchGesture;
    binding.Touch = gesture;
    binding.Trigger = InputTrigger::Pressed;

    Bindings.push_back(binding);
    return *this;
}

InputAxis1D& InputAxis1D::AddKeyboard(KeyCode key, float value, InputTrigger trigger)
{
    InputBinding binding;
    binding.Device = InputBindingDevice::Keyboard;
    binding.KeyboardKey = key;
    binding.ScalarValue = value;
    binding.Trigger = trigger;

    Bindings.push_back(binding);
    return *this;
}

InputAxis1D& InputAxis1D::AddMouse(MouseCode button, float value, InputTrigger trigger)
{
    InputBinding binding;
    binding.Device = InputBindingDevice::MouseButton;
    binding.Mouse = button;
    binding.ScalarValue = value;
    binding.Trigger = trigger;

    Bindings.push_back(binding);
    return *this;
}

InputAxis1D& InputAxis1D::AddGamepad(GamepadButton button, float value, int controllerIndex, InputTrigger trigger)
{
    InputBinding binding;
    binding.Device = InputBindingDevice::GamepadButton;
    binding.Gamepad = button;
    binding.ControllerIndex = controllerIndex;
    binding.ScalarValue = value;
    binding.Trigger = trigger;

    Bindings.push_back(binding);
    return *this;
}

InputAxis2D& InputAxis2D::AddKeyboard(KeyCode key, glm::vec2 value, InputTrigger trigger)
{
    InputBinding binding;
    binding.Device = InputBindingDevice::Keyboard;
    binding.KeyboardKey = key;
    binding.AxisValue = value;
    binding.Trigger = trigger;

    Bindings.push_back(binding);
    return *this;
}

InputAxis2D& InputAxis2D::AddMouseMove()
{
    InputBinding binding;
    binding.Device = InputBindingDevice::MouseMove;

    Normalize = false;

    Bindings.push_back(binding);
    return *this;
}

InputAxis2D& InputAxis2D::AddGamepadStick(GamepadAxis axis, int controllerIndex)
{
    InputBinding binding;
    binding.Device = InputBindingDevice::GamepadAxis2D;
    binding.GamepadAxisValue = axis;
    binding.ControllerIndex = controllerIndex;

    Bindings.push_back(binding);
    return *this;
}

InputAxis2D& InputAxis2D::AddTouchVirtualJoystick()
{
    InputBinding binding;
    binding.Device = InputBindingDevice::TouchAxis2D;
    binding.TouchAxis = Touch::Axis2D::VirtualJoystick;

    Bindings.push_back(binding);
    return *this;
}

InputAxis2D& InputAxis2D::AddTouch(Touch::Axis2D axis, int touchIndex)
{
    InputBinding binding;

    binding.Device = InputBindingDevice::TouchAxis2D;
    binding.TouchAxis = axis;
    binding.TouchIndex = touchIndex;

    if (axis == Touch::Axis2D::Position)
        Normalize = false;

    Bindings.push_back(binding);

    return *this;
}

InputAction& InputActionMap::AddAction(const std::string& name)
{
    InputAction& action = m_Actions[name];
    action.Name = name;
    return action;
}

InputAxis1D& InputActionMap::AddAxis1D(const std::string& name)
{
    InputAxis1D& axis = m_Axes1D[name];
    axis.Name = name;
    return axis;
}

InputAxis2D& InputActionMap::AddAxis2D(const std::string& name)
{
    InputAxis2D& axis = m_Axes2D[name];
    axis.Name = name;
    return axis;
}

const InputAction* InputActionMap::FindAction(const std::string& name) const
{
    const auto it = m_Actions.find(name);
    return it == m_Actions.end() ? nullptr : &it->second;
}

const InputAxis1D* InputActionMap::FindAxis1D(const std::string& name) const
{
    const auto it = m_Axes1D.find(name);
    return it == m_Axes1D.end() ? nullptr : &it->second;
}

const InputAxis2D* InputActionMap::FindAxis2D(const std::string& name) const
{
    const auto it = m_Axes2D.find(name);
    return it == m_Axes2D.end() ? nullptr : &it->second;
}