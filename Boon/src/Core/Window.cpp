#include "Core/Window.h"
#include "Core/Assert.h"
#include "Core/Application.h"
#include "Core/BitFlag.h"
#include "Core/FileSystem.h"

#include "Event/EventBus.h"
#include "Event/WindowEvents.h"

#include <stb_image.h>
#include <GLFW/glfw3.h>

#include <functional>
#include <iostream>

namespace Boon
{
    //========================================================
    // Impl
    //========================================================

    class Window::GlfwWindowImpl final
    {
    public:
        GlfwWindowImpl(const WindowDesc& desc)
            : m_Desc{ desc }
        {
        }

        ~GlfwWindowImpl()
        {
        }

        static std::unique_ptr<GlfwWindowImpl> Create(const WindowDesc& desc)
        {
            return std::make_unique<GlfwWindowImpl>(desc);
        }

        void Init()
        {
            static bool glfwInitialized{ false };

            if (!glfwInitialized)
            {
                if (!glfwInit())
                {
                    std::cout << "Failed to initialize GLFW\n";
                    return;
                }

                glfwInitialized = true;
            }

            if (BitFlag::IsSet(m_Desc.flags, Window::WinConfigFlag::Borderless))
                glfwWindowHint(GLFW_DECORATED, GLFW_FALSE);

            if (!BitFlag::IsSet(m_Desc.flags, Window::WinConfigFlag::Resizable))
                glfwWindowHint(GLFW_RESIZABLE, GLFW_FALSE);

            GLFWmonitor* monitor = nullptr;

            if (BitFlag::IsSet(m_Desc.flags, Window::WinConfigFlag::FullScreen))
                monitor = glfwGetPrimaryMonitor();

            m_pWindow = glfwCreateWindow(
                static_cast<int>(m_Desc.width),
                static_cast<int>(m_Desc.height),
                m_Desc.name.c_str(),
                monitor,
                nullptr);

            if (!m_pWindow)
            {
                std::cout << "Failed to create GLFW window\n";
                return;
            }

            glfwMakeContextCurrent(m_pWindow);

            if (!m_Desc.icon.empty())
                SetWindowIcon(m_pWindow, m_Desc.icon);

#if defined(BOON_PLATFORM_WEB)
            // Browser controls presentation timing
#else
            glfwSwapInterval(
                BitFlag::IsSet(m_Desc.flags, Window::WinConfigFlag::Vsync) ? 1 : 0);
#endif

            glfwSetWindowUserPointer(m_pWindow, this);

            glfwSetFramebufferSizeCallback(m_pWindow, [](GLFWwindow* win, int w, int h)
                {
                    GlfwWindowImpl* pInstance = static_cast<GlfwWindowImpl*>(glfwGetWindowUserPointer(win));
                    if (pInstance)
                        pInstance->OnResize(w, h);
                });

            glfwSetWindowCloseCallback(m_pWindow, [](GLFWwindow* window)
                {
                    auto* self = static_cast<GlfwWindowImpl*>(glfwGetWindowUserPointer(window));
                    if (!self)
                        return;

                    self->GetEventBus().Post(WindowCloseEvent());
                });

            glfwSetKeyCallback(m_pWindow, [](GLFWwindow* win, int key, int, int action, int)
                {
                    auto* self = static_cast<GlfwWindowImpl*>(glfwGetWindowUserPointer(win));
                    if (!self || !self->m_Desc.pInput)
                        return;

                    self->m_Desc.pInput->KeyCallback(key, action);
                });

            glfwSetMouseButtonCallback(m_pWindow, [](GLFWwindow* win, int button, int action, int)
                {
                    auto* self = static_cast<GlfwWindowImpl*>(glfwGetWindowUserPointer(win));
                    if (!self || !self->m_Desc.pInput)
                        return;

                    self->m_Desc.pInput->MouseButtonCallback(button, action);
                });

            glfwSetCursorPosCallback(m_pWindow, [](GLFWwindow* win, double xpos, double ypos)
                {
                    auto* self = static_cast<GlfwWindowImpl*>(glfwGetWindowUserPointer(win));
                    if (!self || !self->m_Desc.pInput)
                        return;

                    self->m_Desc.pInput->CursorPosCallback(xpos, ypos);
                });

            glfwSetScrollCallback(m_pWindow, [](GLFWwindow* win, double xoffset, double yoffset)
                {
                    auto* self = static_cast<GlfwWindowImpl*>(glfwGetWindowUserPointer(win));
                    if (!self || !self->m_Desc.pInput)
                        return;

                    self->m_Desc.pInput->ScrollCallback(xoffset, yoffset);
                });
        }

        void Destroy()
        {
            if (m_pWindow)
            {
                glfwDestroyWindow(m_pWindow);
                m_pWindow = nullptr;
            }

            // Do not glfwTerminate() here if you may create/recreate windows.
            // It should be done once at application shutdown if needed.
        }

        void Update()
        {
            // GLFW is linked statically. Service requests from game DLLs on
            // the host's initialized copy of GLFW during the window tick.
            if (m_TitleDirty && m_pWindow)
            {
                glfwSetWindowTitle(m_pWindow, m_Desc.name.c_str());
                m_TitleDirty = false;
            }
            glfwPollEvents();
        }

        bool CloseRequested = false;
        bool ShouldClose() const
        {
            return CloseRequested || !m_pWindow || glfwWindowShouldClose(m_pWindow);
        }

        void* GetApiWindow()
        {
            return m_pWindow;
        }

        void Present()
        {
            if (m_pWindow)
                glfwSwapBuffers(m_pWindow);
        }

        EventBus& GetEventBus()
        {
            return *m_Desc.pEventBus;
        }

        void SetTitle(const std::string& title)
        {
            if (m_Desc.name != title)
            {
                m_Desc.name = title;
                m_TitleDirty = true;
            }
        }

        uint32_t GetWidth() const
        {
            return m_Desc.width;
        }

        uint32_t GetHeight() const
        {
            return m_Desc.height;
        }

        bool SetWindowIcon(GLFWwindow* window, const std::filesystem::path& path)
        {
#if defined(__EMSCRIPTEN__)
            return false;
#else
            const std::filesystem::path normalizedPath = FileSystem::Normalize(path);

            const Buffer iconData = FileSystem::ReadBytes(normalizedPath);

            if (iconData.Empty())
            {
                std::cerr << "Failed to read window icon: "
                    << normalizedPath.string() << '\n';
                return false;
            }

            int width = 0;
            int height = 0;
            int channels = 0;

            unsigned char* pixels = stbi_load_from_memory(
                iconData.Data(),
                static_cast<int>(iconData.Size()),
                &width,
                &height,
                &channels,
                4);

            if (!pixels)
            {
                std::cerr << "Failed to decode window icon: "
                    << normalizedPath.string() << '\n';
                return false;
            }

            GLFWimage image{};
            image.width = width;
            image.height = height;
            image.pixels = pixels;

            glfwSetWindowIcon(window, 1, &image);

            stbi_image_free(pixels);
            return true;
#endif
        }

    private:
        void OnResize(int width, int height)
        {
            m_Desc.width = static_cast<uint32_t>(width);
            m_Desc.height = static_cast<uint32_t>(height);

            GetEventBus().Post(WindowResizeEvent(width, height));
        }

    private:
        WindowDesc m_Desc;
        bool m_TitleDirty = false;
        GLFWwindow* m_pWindow{ nullptr };
    };

    //========================================================
    // Window
    //========================================================

    Window::Window(const WindowDesc& desc)
        : m_pImpl{ GlfwWindowImpl::Create(desc) }
    {
        Init();
    }

    Window::~Window()
    {
        Destroy();
    }

    void Window::Init()
    {
        if (m_pImpl)
            m_pImpl->Init();
    }

    void Window::Destroy()
    {
        if (m_pImpl)
            m_pImpl->Destroy();
    }

    bool Window::Update()
    {
        if (!m_pImpl)
            return false;

        m_pImpl->Update();
        return ShouldClose();
    }

    void Window::RequestClose()
    {
        if (m_pImpl) m_pImpl->CloseRequested = true;
    }

    bool Window::ShouldClose() const
    {
        return m_pImpl ? m_pImpl->ShouldClose() : true;
    }

    void* Window::GetApiWindow()
    {
        return m_pImpl ? m_pImpl->GetApiWindow() : nullptr;
    }

    void Window::Present()
    {
        if (m_pImpl)
            m_pImpl->Present();
    }

    void Window::SetTitle(const std::string& title)
    {
        if (m_pImpl)
            m_pImpl->SetTitle(title);
    }

    uint32_t Window::GetWidth() const
    {
        return m_pImpl ? m_pImpl->GetWidth() : 0;
    }

    uint32_t Window::GetHeight() const
    {
        return m_pImpl ? m_pImpl->GetHeight() : 0;
    }

    std::shared_ptr<Window> Window::Create(const WindowDesc& desc)
    {
        return std::make_shared<Window>(desc);
    }
}