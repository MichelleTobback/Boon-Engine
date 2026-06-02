#pragma once

#include <memory>
#include <string>
#include <cstdint>

#include "Renderer/Framebuffer.h"
#include "Renderer/IndexBuffer.h"
#include "Renderer/Shader.h"
#include "Renderer/Texture.h"
#include "Renderer/UniformBuffer.h"
#include "Renderer/VertexBuffer.h"
#include "Renderer/VertexInput.h"
#include "Renderer/RHI/RHICommandList.h"
#include "Renderer/ShaderCompiler/ShaderReflection.h"

namespace Boon
{
    enum class RHIBackend
    {
        None = 0,
        OpenGL,
        OpenGLES,
        Vulkan
    };

    class RHIDevice
    {
    public:
        virtual ~RHIDevice() = default;

        virtual RHIBackend GetBackend() const = 0;

        virtual void Init() = 0;
        virtual void Shutdown() = 0;

        virtual RHICommandList& GetImmediateCommandList() = 0;

        virtual std::shared_ptr<VertexBuffer> CreateVertexBuffer(const void* data, uint32_t size) = 0;
        virtual std::shared_ptr<VertexBuffer> CreateVertexBuffer(uint32_t size) = 0;

        virtual std::shared_ptr<IndexBuffer> CreateIndexBuffer(const uint32_t* indices, uint32_t count) = 0;
        virtual std::shared_ptr<VertexInput> CreateVertexInput() = 0;

        virtual std::shared_ptr<Texture2D> CreateTexture2D(const TextureDescriptor& descriptor) = 0;
        virtual std::shared_ptr<Framebuffer> CreateFramebuffer(const FramebufferDescriptor& descriptor) = 0;

        virtual std::shared_ptr<Shader> CreateShader(const std::string& vertexSource, const std::string& fragmentSource, const ShaderReflection& reflection) = 0;
        virtual std::shared_ptr<UniformBuffer> CreateUniformBuffer(size_t size, uint32_t binding) = 0;
    };
}