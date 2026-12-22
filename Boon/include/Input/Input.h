#pragma once

#include <glm/glm.hpp>

#include <cstdint>
#include <string>

#include "KeyCodes.h"
#include "MouseCodes.h"
#include "GamepadCodes.h"
#include "InputTrigger.h"
#include "Core/IWindowEventCallback.h"

namespace Boon
{
    enum class KeyState : uint8_t
    {
        Up = 0,
        Pressed,
        Held,
        Released
    };

    class Input : public IWindowEventCallback
    {
    public:
        struct TouchPoint
        {
            int ID = -1;

            double X = 0.0;
            double Y = 0.0;

            double StartX = 0.0;
            double StartY = 0.0;

            double PreviousX = 0.0;
            double PreviousY = 0.0;

            double DeltaX = 0.0;
            double DeltaY = 0.0;
        };

    public:
        Input();
        ~Input();

        Input(const Input&) = delete;
        Input& operator=(const Input&) = delete;

        void BeginFrame();
        void Update(float deltaTime);

        bool IsKeyPressed(KeyCode key) const;
        bool IsKeyHeld(KeyCode key) const;
        // Physical state without the action buffer, for continuous movement.
        bool IsKeyDown(KeyCode key) const;
        bool IsKeyReleased(KeyCode key) const;
        bool IsKeyTriggered(KeyCode key, InputTrigger trigger) const;

        bool IsMousePressed(MouseCode button) const;
        bool IsMouseHeld(MouseCode button) const;
        bool IsMouseReleased(MouseCode button) const;
        bool IsMouseTriggered(MouseCode button, InputTrigger trigger) const;

        double GetMouseX() const;
        double GetMouseY() const;
        glm::vec2 GetMousePosition() const;
        glm::vec2 GetMouseDelta() const;

        double GetScrollX() const;
        double GetScrollY() const;
        glm::vec2 GetScrollDelta() const;

        void BindAction(const std::string& action, int key);
        bool IsActionPressed(const std::string& action) const;
        bool IsActionHeld(const std::string& action) const;

        bool IsControllerConnected(int controller) const;

        bool IsControllerButtonPressed(int controller, GamepadButtonCode button) const;
        bool IsControllerButtonHeld(int controller, GamepadButtonCode button) const;
        bool IsControllerButtonReleased(int controller, GamepadButtonCode button) const;
        bool IsControllerButtonTriggered(int controller, GamepadButtonCode button, InputTrigger trigger) const;

        float GetControllerAxis(int controller, GamepadAxisCode axis) const;
        glm::vec2 GetControllerLeftStick(int controller) const;
        glm::vec2 GetControllerRightStick(int controller) const;

        void SetDefaultDeadZone(float deadzone);
        void SetDefaultAxisSensitivity(float sensitivity);
        float GetDefaultDeadZone() const;
        float GetDefaultAxisSensitivity() const;

        void SetControllerDeadZone(int controller, float deadzone);
        void SetControllerAxisSensitivity(int controller, float sensitivity);
        float GetControllerDeadZone(int controller) const;
        float GetControllerAxisSensitivity(int controller) const;

        int GetTouchCount() const;

        bool IsTouchPressed(int index = 0) const;
        bool IsTouchHeld(int index = 0) const;
        bool IsTouchReleased(int index = 0) const;

        TouchPoint GetTouch(int index = 0) const;

        glm::vec2 GetTouchVirtualJoystick(int index = 0, float radius = 80.0f) const;

        virtual void KeyCallback(int key, int action) override;
        virtual void MouseButtonCallback(int button, int action) override;
        virtual void CursorPosCallback(double xpos, double ypos) override;
        virtual void ScrollCallback(double xoffset, double yoffset) override;

    private:
        struct Impl;
        Impl* m_pImpl = nullptr;
    };
}
