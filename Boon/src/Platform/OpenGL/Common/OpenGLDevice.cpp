#include "Platform/OpenGL/Common/OpenGLDevice.h"

#include "Platform/OpenGL/Common/OpenGLHeaders.h"

#include "Platform/OpenGL/OpenGLFramebuffer.h"
#include "Platform/OpenGL/OpenGLIndexBuffer.h"
#include "Platform/OpenGL/OpenGLShader.h"
#include "Platform/OpenGL/OpenGLTexture.h"
#include "Platform/OpenGL/OpenGLUniformBuffer.h"
#include "Platform/OpenGL/OpenGLVertexBuffer.h"
#include "Platform/OpenGL/OpenGLVertexInput.h"

#include "BoonDebug/Logger.h"

#if !defined(BOON_PLATFORM_WEB)
#include <GLFW/glfw3.h>
#endif

namespace Boon
{
#if !defined(BOON_PLATFORM_WEB)

    static void OpenGLMessageCallback(
        unsigned source,
        unsigned type,
        unsigned id,
        unsigned severity,
        int,
        const char* message,
        const void*)
    {
        std::string sourceStr;

        switch (source)
        {
        case GL_DEBUG_SOURCE_API:             sourceStr = "API"; break;
        case GL_DEBUG_SOURCE_WINDOW_SYSTEM:   sourceStr = "WINDOW SYSTEM"; break;
        case GL_DEBUG_SOURCE_SHADER_COMPILER: sourceStr = "SHADER COMPILER"; break;
        case GL_DEBUG_SOURCE_THIRD_PARTY:     sourceStr = "THIRD PARTY"; break;
        case GL_DEBUG_SOURCE_APPLICATION:     sourceStr = "APPLICATION"; break;
        case GL_DEBUG_SOURCE_OTHER:           sourceStr = "OTHER"; break;
        default:                              sourceStr = "UNKNOWN"; break;
        }

        std::string typeStr;

        switch (type)
        {
        case GL_DEBUG_TYPE_ERROR:               typeStr = "ERROR"; break;
        case GL_DEBUG_TYPE_DEPRECATED_BEHAVIOR: typeStr = "DEPRECATED BEHAVIOR"; break;
        case GL_DEBUG_TYPE_UNDEFINED_BEHAVIOR:  typeStr = "UNDEFINED BEHAVIOR"; break;
        case GL_DEBUG_TYPE_PORTABILITY:         typeStr = "PORTABILITY"; break;
        case GL_DEBUG_TYPE_PERFORMANCE:         typeStr = "PERFORMANCE"; break;
        case GL_DEBUG_TYPE_OTHER:               typeStr = "OTHER"; break;
        case GL_DEBUG_TYPE_MARKER:              typeStr = "MARKER"; break;
        default:                                typeStr = "UNKNOWN"; break;
        }

        switch (severity)
        {
        case GL_DEBUG_SEVERITY_HIGH:
            BOON_LOG_ERROR("{}", message);
            break;

        case GL_DEBUG_SEVERITY_MEDIUM:
        case GL_DEBUG_SEVERITY_LOW:
            BOON_LOG_WARN("{}", message);
            break;

        default:
            BOON_LOG("[OpenGL][{}] ({}) ID {} : {}", sourceStr, typeStr, id, message);
            break;
        }
    }

#endif

    OpenGLDevice::OpenGLDevice(RHIBackend backend)
        : m_Backend(backend)
    {
    }

    void OpenGLDevice::Init()
    {
#if !defined(BOON_PLATFORM_WEB)
        if (!gladLoadGLLoader((GLADloadproc)glfwGetProcAddress))
        {
            BOON_LOG_ERROR("Failed to initialize GLAD");
            return;
        }

        glEnable(GL_DEBUG_OUTPUT);
        glEnable(GL_DEBUG_OUTPUT_SYNCHRONOUS);
        glDebugMessageCallback(OpenGLMessageCallback, nullptr);
        glDebugMessageControl(
            GL_DONT_CARE,
            GL_DONT_CARE,
            GL_DEBUG_SEVERITY_NOTIFICATION,
            0,
            nullptr,
            GL_FALSE);
#endif

        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

        glEnable(GL_DEPTH_TEST);

#if !defined(BOON_PLATFORM_WEB)
        glEnable(GL_LINE_SMOOTH);
#endif
    }

    void OpenGLDevice::Shutdown()
    {
    }

    std::shared_ptr<VertexBuffer> OpenGLDevice::CreateVertexBuffer(const void* data, uint32_t size)
    {
        return std::make_shared<OpenGLVertexBuffer>(
            reinterpret_cast<float*>(const_cast<void*>(data)),
            size);
    }

    std::shared_ptr<VertexBuffer> OpenGLDevice::CreateVertexBuffer(uint32_t size)
    {
        return std::make_shared<OpenGLVertexBuffer>(size);
    }

    std::shared_ptr<IndexBuffer> OpenGLDevice::CreateIndexBuffer(const uint32_t* indices, uint32_t count)
    {
        return std::make_shared<OpenGLIndexBuffer>(
            const_cast<uint32_t*>(indices),
            count);
    }

    std::shared_ptr<VertexInput> OpenGLDevice::CreateVertexInput()
    {
        return std::make_shared<OpenGLVertexInput>();
    }

    std::shared_ptr<Texture2D> OpenGLDevice::CreateTexture2D(const TextureDescriptor& descriptor)
    {
        return std::make_shared<OpenGLTexture2D>(descriptor);
    }

    std::shared_ptr<Framebuffer> OpenGLDevice::CreateFramebuffer(const FramebufferDescriptor& descriptor)
    {
        return std::make_shared<OpenGLFramebuffer>(descriptor);
    }

    std::shared_ptr<Shader> OpenGLDevice::CreateShader(
        const std::string& vertexSource,
        const std::string& fragmentSource,
        const ShaderReflection& reflection)
    {
        return std::make_shared<OpenGLShader>(vertexSource, fragmentSource, reflection);
    }

    std::shared_ptr<UniformBuffer> OpenGLDevice::CreateUniformBuffer(size_t size, uint32_t binding)
    {
        return std::make_shared<OpenGLUniformBuffer>(size, binding);
    }
}