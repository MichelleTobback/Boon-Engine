#pragma once

#include "Input/InputTrigger.h"
#include "Input/Input.h"

#include <Input/MouseCodes.h>
#include <Input/GamepadCodes.h>
#include <Input/TouchCodes.h>

#include <glm/glm.hpp>

namespace Boon
{
    enum class InputBindingDevice
    {
        Keyboard,
        MouseButton,
        MouseMove,
        GamepadButton,
        GamepadAxis2D,
        TouchGesture,
        TouchAxis2D
    };

    enum class GamepadButton
    {
        South,
        East,
        West,
        North,
        LeftShoulder,
        RightShoulder,
        Start,
        Select
    };

    enum class GamepadAxis
    {
        LeftStick,
        RightStick
    };

    struct InputBinding
    {
        InputBindingDevice Device = InputBindingDevice::Keyboard;
        InputTrigger Trigger = InputTrigger::Held;

        KeyCode KeyboardKey{};

        MouseCode Mouse{};
        GamepadButton Gamepad{};
        GamepadAxis GamepadAxisValue{};
        Touch::Gesture Touch{};
        Touch::Axis2D TouchAxis{};

        int TouchIndex = 0;

        int ControllerIndex = 0;

        float ScalarValue = 0.0f;
        glm::vec2 AxisValue{ 0.0f };
    };
}