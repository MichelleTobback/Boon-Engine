#include "Input/Input.h"

#include "Core/Application.h"
#include "Core/ServiceLocator.h"
#include <Core/Time.h>

#include <GLFW/glfw3.h>

#ifdef __EMSCRIPTEN__
#include <emscripten/html5.h>
#endif

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <string>
#include <unordered_map>
#include <vector>

namespace Boon
{
    struct Input::Impl
    {
        static constexpr int MAX_KEYS = 512;
        static constexpr int MAX_MOUSE_BUTTONS = 8;
        static constexpr int MAX_CONTROLLERS = 4;
        static constexpr int MAX_TOUCHES = 8;

        static constexpr int KEY_ARRAY_SIZE = (MAX_KEYS + 63) / 64;
        static constexpr int MOUSE_ARRAY_SIZE = (MAX_MOUSE_BUTTONS + 63) / 64;
        static constexpr int CONTROLLER_BUTTON_ARRAY_SIZE =
            (static_cast<int>(Gamepad::ButtonLast) + 64) / 64;

        uint64_t keyStates[KEY_ARRAY_SIZE]{};
        uint64_t pressedKeys[KEY_ARRAY_SIZE]{};
        uint64_t releasedKeys[KEY_ARRAY_SIZE]{};

        float keyPressBufferTimers[MAX_KEYS]{};
        float keyReleaseBufferTimers[MAX_KEYS]{};
        static constexpr float INPUT_BUFFER_TIME = 0.12f;

        uint64_t mouseStates[MOUSE_ARRAY_SIZE]{};
        uint64_t pressedMouse[MOUSE_ARRAY_SIZE]{};
        uint64_t releasedMouse[MOUSE_ARRAY_SIZE]{};

        double mouseX = 0.0;
        double mouseY = 0.0;
        double previousMouseX = 0.0;
        double previousMouseY = 0.0;
        double mouseDeltaX = 0.0;
        double mouseDeltaY = 0.0;

        double scrollX = 0.0;
        double scrollY = 0.0;

        float defaultDeadZone = 0.15f;
        float defaultAxisSensitivity = 1.0f;

        std::unordered_map<std::string, std::vector<int>> actionMap;

        struct Controller
        {
            bool connected = false;

            uint64_t buttonStates[CONTROLLER_BUTTON_ARRAY_SIZE]{};
            uint64_t pressedButtons[CONTROLLER_BUTTON_ARRAY_SIZE]{};
            uint64_t releasedButtons[CONTROLLER_BUTTON_ARRAY_SIZE]{};

            float axes[static_cast<int>(Gamepad::AxisLast) + 1]{};

            float deadZone = 0.15f;
            float axisSensitivity = 1.0f;
        };

        Controller controllers[MAX_CONTROLLERS]{};

        struct Touch
        {
            int id = -1;

            double x = 0.0;
            double y = 0.0;

            double startX = 0.0;
            double startY = 0.0;

            double previousX = 0.0;
            double previousY = 0.0;

            double deltaX = 0.0;
            double deltaY = 0.0;

            bool down = false;
            bool pressed = false;
            bool released = false;

            bool TapBuffered = false;
            float TapBufferTimer = 0.0f;
        };

        Touch touches[MAX_TOUCHES]{};

        Impl()
        {
#ifdef __EMSCRIPTEN__
            emscripten_set_keydown_callback(
                EMSCRIPTEN_EVENT_TARGET_WINDOW,
                this,
                true,
                KeyDownCallbackStatic
            );

            emscripten_set_keyup_callback(
                EMSCRIPTEN_EVENT_TARGET_WINDOW,
                this,
                true,
                KeyUpCallbackStatic
            );

            emscripten_set_touchstart_callback("#canvas", this, true, TouchCallbackStatic);
            emscripten_set_touchmove_callback("#canvas", this, true, TouchCallbackStatic);
            emscripten_set_touchend_callback("#canvas", this, true, TouchCallbackStatic);
            emscripten_set_touchcancel_callback("#canvas", this, true, TouchCallbackStatic);
#endif
        }

        void BeginFrame()
        {
            std::memset(pressedMouse, 0, sizeof(pressedMouse));
            std::memset(releasedMouse, 0, sizeof(releasedMouse));

            for (Controller& controller : controllers)
            {
                std::memset(controller.pressedButtons, 0, sizeof(controller.pressedButtons));
                std::memset(controller.releasedButtons, 0, sizeof(controller.releasedButtons));
            }

            mouseDeltaX = 0.0;
            mouseDeltaY = 0.0;

            scrollX = 0.0;
            scrollY = 0.0;

            for (Touch& touch : touches)
            {
                if (touch.released)
                {
                    touch.id = -1;
                    touch.down = false;
                }

                touch.pressed = false;
                touch.released = false;
                touch.deltaX = 0.0;
                touch.deltaY = 0.0;
            }
        }

        void Update(float deltaTime)
        {
            const float dt = deltaTime;

            for (int key = 0; key < MAX_KEYS; ++key)
            {
                const int idx = key / 64;
                const uint64_t mask = 1ULL << (key % 64);

                if (keyPressBufferTimers[key] > 0.0f)
                {
                    keyPressBufferTimers[key] -= dt;

                    if (keyPressBufferTimers[key] <= 0.0f)
                    {
                        keyPressBufferTimers[key] = 0.0f;
                        pressedKeys[idx] &= ~mask;
                    }
                }

                if (keyReleaseBufferTimers[key] > 0.0f)
                {
                    keyReleaseBufferTimers[key] -= dt;

                    if (keyReleaseBufferTimers[key] <= 0.0f)
                    {
                        keyReleaseBufferTimers[key] = 0.0f;
                        releasedKeys[idx] &= ~mask;
                    }
                }
            }

            for (int controller = 0; controller < MAX_CONTROLLERS; ++controller)
                UpdateController(controller);

            for (Touch& touch : touches)
            {
                if (touch.TapBuffered)
                {
                    touch.TapBufferTimer -= dt;

                    if (touch.TapBufferTimer <= 0.0f)
                    {
                        touch.TapBuffered = false;
                        touch.TapBufferTimer = 0.0f;
                    }
                }
            }
        }

        static float ApplyDeadZone(float value, float deadZone)
        {
            const float absValue = std::fabs(value);

            if (absValue < deadZone)
                return 0.0f;

            return ((absValue - deadZone) / (1.0f - deadZone)) *
                (value > 0.0f ? 1.0f : -1.0f);
        }

        void UpdateController(int controllerIndex)
        {
#ifdef __EMSCRIPTEN__
            controllers[controllerIndex].connected = false;
            return;
#else
            Controller& controller = controllers[controllerIndex];

            if (!glfwJoystickPresent(controllerIndex))
            {
                controller.connected = false;

                std::memset(controller.buttonStates, 0, sizeof(controller.buttonStates));
                std::memset(controller.pressedButtons, 0, sizeof(controller.pressedButtons));
                std::memset(controller.releasedButtons, 0, sizeof(controller.releasedButtons));
                std::memset(controller.axes, 0, sizeof(controller.axes));

                return;
            }

            GLFWgamepadstate state{};

            if (!glfwGetGamepadState(controllerIndex, &state))
            {
                controller.connected = false;
                return;
            }

            controller.connected = true;

            for (int button = 0; button <= static_cast<int>(Gamepad::ButtonLast); ++button)
            {
                const bool down = state.buttons[button] == GLFW_PRESS;

                const int idx = button / 64;
                const uint64_t mask = 1ULL << (button % 64);

                const bool wasDown = (controller.buttonStates[idx] & mask) != 0;

                if (down)
                    controller.buttonStates[idx] |= mask;
                else
                    controller.buttonStates[idx] &= ~mask;

                if (down && !wasDown)
                    controller.pressedButtons[idx] |= mask;

                if (!down && wasDown)
                    controller.releasedButtons[idx] |= mask;
            }

            for (int axis = 0; axis <= static_cast<int>(Gamepad::AxisLast); ++axis)
            {
                float value = state.axes[axis];

                value = ApplyDeadZone(value, controller.deadZone);
                value *= controller.axisSensitivity;

                controller.axes[axis] = std::clamp(value, -1.0f, 1.0f);
            }
#endif
        }

        KeyState GetKeyState(KeyCode key) const
        {
            const int keyIndex = static_cast<int>(key);

            if (keyIndex < 0 || keyIndex >= MAX_KEYS)
                return KeyState::Up;

            const int idx = keyIndex / 64;
            const uint64_t mask = 1ULL << (keyIndex % 64);

            if (pressedKeys[idx] & mask)
                return KeyState::Pressed;

            if (releasedKeys[idx] & mask)
                return KeyState::Released;

            if (keyStates[idx] & mask)
                return KeyState::Held;

            return KeyState::Up;
        }

        KeyState GetMouseState(MouseCode button) const
        {
            const int buttonIndex = static_cast<int>(button);

            if (buttonIndex < 0 || buttonIndex >= MAX_MOUSE_BUTTONS)
                return KeyState::Up;

            const int idx = buttonIndex / 64;
            const uint64_t mask = 1ULL << (buttonIndex % 64);

            if (pressedMouse[idx] & mask)
                return KeyState::Pressed;

            if (releasedMouse[idx] & mask)
                return KeyState::Released;

            if (mouseStates[idx] & mask)
                return KeyState::Held;

            return KeyState::Up;
        }

        KeyState GetControllerButtonState(int controllerIndex, GamepadButtonCode button) const
        {
            if (controllerIndex < 0 || controllerIndex >= MAX_CONTROLLERS)
                return KeyState::Up;

            const Controller& controller = controllers[controllerIndex];

            if (!controller.connected)
                return KeyState::Up;

            const int buttonIndex = static_cast<int>(button);

            if (buttonIndex < 0 || buttonIndex > static_cast<int>(Gamepad::ButtonLast))
                return KeyState::Up;

            const int idx = buttonIndex / 64;
            const uint64_t mask = 1ULL << (buttonIndex % 64);

            if (controller.pressedButtons[idx] & mask)
                return KeyState::Pressed;

            if (controller.releasedButtons[idx] & mask)
                return KeyState::Released;

            if (controller.buttonStates[idx] & mask)
                return KeyState::Held;

            return KeyState::Up;
        }

        bool IsTriggered(KeyState state, InputTrigger trigger) const
        {
            switch (trigger)
            {
            case InputTrigger::Pressed:
                return state == KeyState::Pressed;

            case InputTrigger::Released:
                return state == KeyState::Released;

            case InputTrigger::Held:
                return state == KeyState::Held || state == KeyState::Pressed;

            default:
                return false;
            }
        }

        bool IsActionPressed(const std::string& action) const
        {
            const auto it = actionMap.find(action);

            if (it == actionMap.end())
                return false;

            for (int key : it->second)
            {
                if (GetKeyState(static_cast<KeyCode>(key)) == KeyState::Pressed)
                    return true;
            }

            return false;
        }

        bool IsActionHeld(const std::string& action) const
        {
            const auto it = actionMap.find(action);

            if (it == actionMap.end())
                return false;

            for (int key : it->second)
            {
                const KeyState state = GetKeyState(static_cast<KeyCode>(key));

                if (state == KeyState::Held || state == KeyState::Pressed)
                    return true;
            }

            return false;
        }

        int FindTouchByID(int id) const
        {
            for (int i = 0; i < MAX_TOUCHES; ++i)
            {
                if (touches[i].id == id)
                    return i;
            }

            return -1;
        }

        int FindFreeTouchSlot() const
        {
            for (int i = 0; i < MAX_TOUCHES; ++i)
            {
                if (!touches[i].down && touches[i].id == -1)
                    return i;
            }

            for (int i = 0; i < MAX_TOUCHES; ++i)
            {
                if (!touches[i].down)
                    return i;
            }

            return -1;
        }

        void TouchStart(int id, double x, double y)
        {
            int index = FindTouchByID(id);

            if (index < 0)
                index = FindFreeTouchSlot();

            if (index < 0)
                return;

            Touch& touch = touches[index];

            touch.id = id;

            touch.x = x;
            touch.y = y;

            touch.startX = x;
            touch.startY = y;

            touch.previousX = x;
            touch.previousY = y;

            touch.deltaX = 0.0;
            touch.deltaY = 0.0;

            touch.down = true;
            touch.pressed = true;
            touch.released = false;

            touch.TapBuffered = true;
            touch.TapBufferTimer = 0.12f;

            previousMouseX = mouseX;
            previousMouseY = mouseY;
            mouseX = x;
            mouseY = y;
        }

        void TouchMove(int id, double x, double y)
        {
            const int index = FindTouchByID(id);

            if (index < 0)
                return;

            Touch& touch = touches[index];

            touch.previousX = touch.x;
            touch.previousY = touch.y;

            touch.x = x;
            touch.y = y;

            touch.deltaX += touch.x - touch.previousX;
            touch.deltaY += touch.y - touch.previousY;

            previousMouseX = mouseX;
            previousMouseY = mouseY;

            mouseX = x;
            mouseY = y;

            mouseDeltaX += mouseX - previousMouseX;
            mouseDeltaY += mouseY - previousMouseY;
        }

        void TouchEnd(int id, double x, double y)
        {
            const int index = FindTouchByID(id);

            if (index < 0)
                return;

            Touch& touch = touches[index];

            touch.previousX = touch.x;
            touch.previousY = touch.y;

            touch.x = x;
            touch.y = y;

            touch.deltaX += touch.x - touch.previousX;
            touch.deltaY += touch.y - touch.previousY;

            touch.down = false;
            touch.pressed = false;
            touch.released = true;

            previousMouseX = mouseX;
            previousMouseY = mouseY;

            mouseX = x;
            mouseY = y;

            mouseDeltaX += mouseX - previousMouseX;
            mouseDeltaY += mouseY - previousMouseY;
        }

        static void KeyCallbackStatic(GLFWwindow*, int key, int, int action, int)
        {
            ServiceLocator::Get<Input>().m_pImpl->KeyCallback(key, action);
        }

        static void MouseButtonCallbackStatic(GLFWwindow*, int button, int action, int)
        {
            ServiceLocator::Get<Input>().m_pImpl->MouseButtonCallback(button, action);
        }

        static void CursorPosCallbackStatic(GLFWwindow*, double xpos, double ypos)
        {
            ServiceLocator::Get<Input>().m_pImpl->CursorPosCallback(xpos, ypos);
        }

        static void ScrollCallbackStatic(GLFWwindow*, double xoffset, double yoffset)
        {
            ServiceLocator::Get<Input>().m_pImpl->ScrollCallback(xoffset, yoffset);
        }

#ifdef __EMSCRIPTEN__
        static EM_BOOL KeyDownCallbackStatic(int, const EmscriptenKeyboardEvent* event, void* userData)
        {
            Impl* input = static_cast<Impl*>(userData);

            if (std::strcmp(event->code, "Space") == 0 ||
                std::strcmp(event->key, " ") == 0)
            {
                input->KeyCallback(Key::Space, GLFW_PRESS);
                return EM_TRUE;
            }

            return EM_FALSE;
        }

        static EM_BOOL KeyUpCallbackStatic(int, const EmscriptenKeyboardEvent* event, void* userData)
        {
            Impl* input = static_cast<Impl*>(userData);

            if (std::strcmp(event->code, "Space") == 0 ||
                std::strcmp(event->key, " ") == 0)
            {
                input->KeyCallback(Key::Space, GLFW_RELEASE);
                return EM_TRUE;
            }

            return EM_FALSE;
        }

        static EM_BOOL TouchCallbackStatic(int eventType, const EmscriptenTouchEvent* event, void* userData)
        {
            Impl* input = static_cast<Impl*>(userData);

            double cssWidth = 0.0;
            double cssHeight = 0.0;

            emscripten_get_element_css_size("#canvas", &cssWidth, &cssHeight);

            int canvasWidth = 0;
            int canvasHeight = 0;

            emscripten_get_canvas_element_size("#canvas", &canvasWidth, &canvasHeight);

            const double scaleX = cssWidth > 0.0
                ? static_cast<double>(canvasWidth) / cssWidth
                : 1.0;

            const double scaleY = cssHeight > 0.0
                ? static_cast<double>(canvasHeight) / cssHeight
                : 1.0;

            for (int i = 0; i < event->numTouches; ++i)
            {
                const EmscriptenTouchPoint& point = event->touches[i];

                if (!point.isChanged)
                    continue;

                const int id = point.identifier;

                const double x = static_cast<double>(point.targetX) * scaleX;
                const double y = static_cast<double>(point.targetY) * scaleY;

                switch (eventType)
                {
                case EMSCRIPTEN_EVENT_TOUCHSTART:
                    input->TouchStart(id, x, y);
                    break;

                case EMSCRIPTEN_EVENT_TOUCHMOVE:
                    input->TouchMove(id, x, y);
                    break;

                case EMSCRIPTEN_EVENT_TOUCHEND:
                case EMSCRIPTEN_EVENT_TOUCHCANCEL:
                    input->TouchEnd(id, x, y);
                    break;

                default:
                    break;
                }
            }

            return EM_TRUE;
        }
#endif

        void KeyCallback(int key, int action)
        {
            if (key < 0 || key >= MAX_KEYS)
                return;

            const int idx = key / 64;
            const uint64_t mask = 1ULL << (key % 64);

            if (action == GLFW_PRESS)
            {
                if (!(keyStates[idx] & mask))
                {
                    pressedKeys[idx] |= mask;
                    keyPressBufferTimers[key] = INPUT_BUFFER_TIME;
                }

                keyStates[idx] |= mask;
            }
            else if (action == GLFW_RELEASE)
            {
                releasedKeys[idx] |= mask;
                keyReleaseBufferTimers[key] = INPUT_BUFFER_TIME;

                keyStates[idx] &= ~mask;
            }
        }

        void MouseButtonCallback(int button, int action)
        {
            if (button < 0 || button >= MAX_MOUSE_BUTTONS)
                return;

            const int idx = button / 64;
            const uint64_t mask = 1ULL << (button % 64);

            if (action == GLFW_PRESS)
            {
                if (!(mouseStates[idx] & mask))
                    pressedMouse[idx] |= mask;

                mouseStates[idx] |= mask;
            }
            else if (action == GLFW_RELEASE)
            {
                releasedMouse[idx] |= mask;
                mouseStates[idx] &= ~mask;
            }
        }

        void CursorPosCallback(double xpos, double ypos)
        {
            previousMouseX = mouseX;
            previousMouseY = mouseY;

            mouseX = xpos;
            mouseY = ypos;

            mouseDeltaX += mouseX - previousMouseX;
            mouseDeltaY += mouseY - previousMouseY;
        }

        void ScrollCallback(double xoffset, double yoffset)
        {
            scrollX += xoffset;
            scrollY += yoffset;
        }
    };

    Input::Input()
        : m_pImpl(new Impl())
    {
    }

    Input::~Input()
    {
        delete m_pImpl;
        m_pImpl = nullptr;
    }

    void Input::BeginFrame()
    {
        m_pImpl->BeginFrame();
    }

    void Input::Update(float deltaTime)
    {
        m_pImpl->Update(deltaTime);
    }

    bool Input::IsKeyPressed(KeyCode key) const
    {
        return m_pImpl->GetKeyState(key) == KeyState::Pressed;
    }

    bool Input::IsKeyDown(KeyCode key) const
    {
        const unsigned k = static_cast<unsigned>(key);
        return k < Impl::MAX_KEYS && (m_pImpl->keyStates[k / 64] & (1ULL << (k % 64)));
    }

    bool Input::IsKeyHeld(KeyCode key) const
    {
        const KeyState state = m_pImpl->GetKeyState(key);
        return state == KeyState::Held || state == KeyState::Pressed;
    }

    bool Input::IsKeyReleased(KeyCode key) const
    {
        return m_pImpl->GetKeyState(key) == KeyState::Released;
    }

    bool Input::IsKeyTriggered(KeyCode key, InputTrigger trigger) const
    {
        return m_pImpl->IsTriggered(m_pImpl->GetKeyState(key), trigger);
    }

    bool Input::IsMousePressed(MouseCode button) const
    {
        return m_pImpl->GetMouseState(button) == KeyState::Pressed;
    }

    bool Input::IsMouseHeld(MouseCode button) const
    {
        const KeyState state = m_pImpl->GetMouseState(button);
        return state == KeyState::Held || state == KeyState::Pressed;
    }

    bool Input::IsMouseReleased(MouseCode button) const
    {
        return m_pImpl->GetMouseState(button) == KeyState::Released;
    }

    bool Input::IsMouseTriggered(MouseCode button, InputTrigger trigger) const
    {
        return m_pImpl->IsTriggered(m_pImpl->GetMouseState(button), trigger);
    }

    double Input::GetMouseX() const
    {
        return m_pImpl->mouseX;
    }

    double Input::GetMouseY() const
    {
        return m_pImpl->mouseY;
    }

    glm::vec2 Input::GetMousePosition() const
    {
        return {
            static_cast<float>(m_pImpl->mouseX),
            static_cast<float>(m_pImpl->mouseY)
        };
    }

    glm::vec2 Input::GetMouseDelta() const
    {
        return {
            static_cast<float>(m_pImpl->mouseDeltaX),
            static_cast<float>(m_pImpl->mouseDeltaY)
        };
    }

    double Input::GetScrollX() const
    {
        return m_pImpl->scrollX;
    }

    double Input::GetScrollY() const
    {
        return m_pImpl->scrollY;
    }

    glm::vec2 Input::GetScrollDelta() const
    {
        return {
            static_cast<float>(m_pImpl->scrollX),
            static_cast<float>(m_pImpl->scrollY)
        };
    }

    void Input::BindAction(const std::string& action, int key)
    {
        m_pImpl->actionMap[action].push_back(key);
    }

    bool Input::IsActionPressed(const std::string& action) const
    {
        return m_pImpl->IsActionPressed(action);
    }

    bool Input::IsActionHeld(const std::string& action) const
    {
        return m_pImpl->IsActionHeld(action);
    }

    bool Input::IsControllerConnected(int controller) const
    {
        if (controller < 0 || controller >= Impl::MAX_CONTROLLERS)
            return false;

        return m_pImpl->controllers[controller].connected;
    }

    bool Input::IsControllerButtonPressed(int controller, GamepadButtonCode button) const
    {
        return m_pImpl->GetControllerButtonState(controller, button) == KeyState::Pressed;
    }

    bool Input::IsControllerButtonHeld(int controller, GamepadButtonCode button) const
    {
        const KeyState state = m_pImpl->GetControllerButtonState(controller, button);
        return state == KeyState::Held || state == KeyState::Pressed;
    }

    bool Input::IsControllerButtonReleased(int controller, GamepadButtonCode button) const
    {
        return m_pImpl->GetControllerButtonState(controller, button) == KeyState::Released;
    }

    bool Input::IsControllerButtonTriggered(
        int controller,
        GamepadButtonCode button,
        InputTrigger trigger) const
    {
        return m_pImpl->IsTriggered(
            m_pImpl->GetControllerButtonState(controller, button),
            trigger);
    }

    float Input::GetControllerAxis(int controller, GamepadAxisCode axis) const
    {
        if (controller < 0 || controller >= Impl::MAX_CONTROLLERS)
            return 0.0f;

        if (!m_pImpl->controllers[controller].connected)
            return 0.0f;

        const int axisIndex = static_cast<int>(axis);

        if (axisIndex < 0 || axisIndex > static_cast<int>(Gamepad::AxisLast))
            return 0.0f;

        return m_pImpl->controllers[controller].axes[axisIndex];
    }

    glm::vec2 Input::GetControllerLeftStick(int controller) const
    {
        return {
            GetControllerAxis(controller, Gamepad::AxisLeftX),
            -GetControllerAxis(controller, Gamepad::AxisLeftY)
        };
    }

    glm::vec2 Input::GetControllerRightStick(int controller) const
    {
        return {
            GetControllerAxis(controller, Gamepad::AxisRightX),
            -GetControllerAxis(controller, Gamepad::AxisRightY)
        };
    }

    void Input::SetDefaultDeadZone(float deadzone)
    {
        m_pImpl->defaultDeadZone = std::clamp(deadzone, 0.0f, 0.95f);

        for (auto& controller : m_pImpl->controllers)
            controller.deadZone = m_pImpl->defaultDeadZone;
    }

    void Input::SetDefaultAxisSensitivity(float sensitivity)
    {
        m_pImpl->defaultAxisSensitivity = std::max(0.0f, sensitivity);

        for (auto& controller : m_pImpl->controllers)
            controller.axisSensitivity = m_pImpl->defaultAxisSensitivity;
    }

    float Input::GetDefaultDeadZone() const
    {
        return m_pImpl->defaultDeadZone;
    }

    float Input::GetDefaultAxisSensitivity() const
    {
        return m_pImpl->defaultAxisSensitivity;
    }

    void Input::SetControllerDeadZone(int controller, float deadzone)
    {
        if (controller < 0 || controller >= Impl::MAX_CONTROLLERS)
            return;

        m_pImpl->controllers[controller].deadZone =
            std::clamp(deadzone, 0.0f, 0.95f);
    }

    void Input::SetControllerAxisSensitivity(int controller, float sensitivity)
    {
        if (controller < 0 || controller >= Impl::MAX_CONTROLLERS)
            return;

        m_pImpl->controllers[controller].axisSensitivity =
            std::max(0.0f, sensitivity);
    }

    float Input::GetControllerDeadZone(int controller) const
    {
        if (controller < 0 || controller >= Impl::MAX_CONTROLLERS)
            return 0.0f;

        return m_pImpl->controllers[controller].deadZone;
    }

    float Input::GetControllerAxisSensitivity(int controller) const
    {
        if (controller < 0 || controller >= Impl::MAX_CONTROLLERS)
            return 0.0f;

        return m_pImpl->controllers[controller].axisSensitivity;
    }

    int Input::GetTouchCount() const
    {
        int count = 0;

        for (int i = 0; i < Impl::MAX_TOUCHES; ++i)
        {
            const auto& touch = m_pImpl->touches[i];

            if (touch.down || touch.pressed || touch.released)
                ++count;
        }

        return count;
    }

    bool Input::IsTouchPressed(int index) const
    {
        if (index < 0 || index >= Impl::MAX_TOUCHES)
            return false;

        return m_pImpl->touches[index].TapBuffered;
    }

    bool Input::IsTouchHeld(int index) const
    {
        if (index < 0 || index >= Impl::MAX_TOUCHES)
            return false;

        return m_pImpl->touches[index].down || m_pImpl->touches[index].pressed;
    }

    bool Input::IsTouchReleased(int index) const
    {
        if (index < 0 || index >= Impl::MAX_TOUCHES)
            return false;

        return m_pImpl->touches[index].released;
    }

    Input::TouchPoint Input::GetTouch(int index) const
    {
        if (index < 0 || index >= Impl::MAX_TOUCHES)
            return {};

        const auto& touch = m_pImpl->touches[index];

        return {
            touch.id,
            touch.x,
            touch.y,
            touch.startX,
            touch.startY,
            touch.previousX,
            touch.previousY,
            touch.deltaX,
            touch.deltaY
        };
    }

    glm::vec2 Input::GetTouchVirtualJoystick(int index, float radius) const
    {
        if (index < 0 || index >= Impl::MAX_TOUCHES)
            return {};

        if (radius <= 0.0f)
            return {};

        const auto& touch = m_pImpl->touches[index];

        if (!touch.down && !touch.pressed)
            return {};

        glm::vec2 value{
            static_cast<float>(touch.x - touch.startX),
            static_cast<float>(touch.y - touch.startY)
        };

        value /= radius;

        value.y *= -1.0f;

        const float length = glm::length(value);

        if (length > 1.0f)
            value /= length;

        return value;
    }

    void Input::KeyCallback(int key, int action)
    {
        m_pImpl->KeyCallback(key, action);
    }

    void Input::MouseButtonCallback(int button, int action)
    {
        m_pImpl->MouseButtonCallback(button, action);
    }

    void Input::CursorPosCallback(double xpos, double ypos)
    {
        m_pImpl->CursorPosCallback(xpos, ypos);
    }

    void Input::ScrollCallback(double xoffset, double yoffset)
    {
        m_pImpl->ScrollCallback(xoffset, yoffset);
    }
}
