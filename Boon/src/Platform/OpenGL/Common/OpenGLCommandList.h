#pragma once

#include "Renderer/RHI/RHICommandList.h"

namespace Boon
{
    class OpenGLCommandList final : public RHICommandList
    {
    public:
        void BeginFrame() override;
        void EndFrame() override;

        void SetViewport(const RHIViewport& viewport) override;
        void SetClearColor(const glm::vec4& color) override;
        void Clear() override;

        void DrawIndexed(const std::shared_ptr<VertexInput>& vertexInput, uint32_t indexCount = 0) override;
        void DrawArrays(const std::shared_ptr<VertexInput>& vertexInput, uint32_t vertexCount = 0) override;
        void DrawLines(const std::shared_ptr<VertexInput>& vertexInput, uint32_t lineCount = 0) override;
    };
}