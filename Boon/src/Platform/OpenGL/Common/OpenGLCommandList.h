#pragma once

#include "Renderer/RHI/RHICommandList.h"

namespace Boon
{
    class OpenGLCommandList final : public RHICommandList
    {
    public:
        ~OpenGLCommandList() override;
        void BeginFrame() override;
        void EndFrame() override;

        void SetViewport(const RHIViewport& viewport) override;
        void SetClearColor(const glm::vec4& color) override;
        void Clear() override;

        void DrawIndexed(const std::shared_ptr<VertexInput>& vertexInput, uint32_t indexCount = 0, uint32_t firstIndex = 0, uint32_t instanceCount = 1) override;
        float BeginGpuTimer() override;
        void EndGpuTimer() override;
        void DrawArrays(const std::shared_ptr<VertexInput>& vertexInput, uint32_t vertexCount = 0) override;
        void DrawLines(const std::shared_ptr<VertexInput>& vertexInput, uint32_t lineCount = 0) override;

    private:
        uint32_t m_TimerQueries[4]{};
        uint32_t m_TimerRead = 0, m_TimerWrite = 0, m_TimerIssued = 0;
        bool m_Active = false;
    };
}
