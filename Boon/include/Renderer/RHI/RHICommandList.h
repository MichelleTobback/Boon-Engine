#pragma once

#include <cstdint>
#include <memory>

#include <glm/glm.hpp>

namespace Boon
{
    class VertexInput;

    struct RHIViewport
    {
        uint32_t X = 0;
        uint32_t Y = 0;
        uint32_t Width = 0;
        uint32_t Height = 0;
    };

    class RHICommandList
    {
    public:
        virtual ~RHICommandList() = default;

        virtual void BeginFrame() = 0;
        virtual void EndFrame() = 0;

        virtual void SetViewport(const RHIViewport& viewport) = 0;
        virtual void SetClearColor(const glm::vec4& color) = 0;
        virtual void Clear() = 0;

        virtual void DrawIndexed(const std::shared_ptr<VertexInput>& vertexInput, uint32_t indexCount = 0, uint32_t firstIndex = 0, uint32_t instanceCount = 1) = 0;
        virtual float BeginGpuTimer() { return 0.f; }
        virtual void EndGpuTimer() { }
        virtual void DrawArrays(const std::shared_ptr<VertexInput>& vertexInput, uint32_t vertexCount = 0) = 0;
        virtual void DrawLines(const std::shared_ptr<VertexInput>& vertexInput, uint32_t lineCount = 0) = 0;
    };
}
