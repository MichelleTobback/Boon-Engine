#pragma once

#include "Renderer/RHI/RHIDevice.h"
#include "Platform/OpenGL/Common/OpenGLCommandList.h"

namespace Boon
{
    class OpenGLDevice final : public RHIDevice
    {
    public:
        explicit OpenGLDevice(RHIBackend backend);

        void Init() override;
        void Shutdown() override;

        RHIBackend GetBackend() const override { return m_Backend; }

        std::shared_ptr<VertexBuffer> CreateVertexBuffer(const void* data, uint32_t size) override;
        std::shared_ptr<VertexBuffer> CreateVertexBuffer(uint32_t size) override;

        std::shared_ptr<IndexBuffer> CreateIndexBuffer(const uint32_t* indices, uint32_t count) override;

        std::shared_ptr<VertexInput> CreateVertexInput() override;

        std::shared_ptr<Texture2D> CreateTexture2D(const TextureDescriptor& descriptor) override;

        std::shared_ptr<Framebuffer> CreateFramebuffer(const FramebufferDescriptor& descriptor) override;

        std::shared_ptr<Shader> CreateShader(const std::string& vertexSource, const std::string& fragmentSource, const ShaderReflection& reflection) override;

        std::shared_ptr<UniformBuffer> CreateUniformBuffer(size_t size, uint32_t binding) override;

        RHICommandList& GetImmediateCommandList() override { return m_ImmediateCommandList; }

    private:
        RHIBackend m_Backend = RHIBackend::None;

        OpenGLCommandList m_ImmediateCommandList;
    };
}