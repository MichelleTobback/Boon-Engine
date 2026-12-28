#include "Renderer/Renderer.h"

#include "Renderer/RHI/RHIContext.h"

using namespace Boon;

static RHICommandList& Cmd()
{
    return RHIContext::GetDevice().GetImmediateCommandList();
}

void Renderer::Init()
{
    RHIContext::Init();
    RHIContext::GetDevice().Init();
}

void Renderer::Shutdown()
{
    if (RHIDevice* device = RHIContext::TryGetDevice())
        device->Shutdown();

    RHIContext::Shutdown();
}

void Renderer::BeginFrame()
{
    Cmd().BeginFrame();
}

void Renderer::EndFrame()
{
    Cmd().EndFrame();
}

void Renderer::SetViewport(uint32_t x, uint32_t y, uint32_t width, uint32_t height)
{
    Cmd().SetViewport({ x, y, width, height });
}

void Renderer::SetClearColor(const glm::vec4& color)
{
    Cmd().SetClearColor(color);
}

void Renderer::Clear()
{
    Cmd().Clear();
}

void Renderer::DrawIndexed(const std::shared_ptr<VertexInput>& vertexInput, uint32_t indexCount, uint32_t firstIndex, uint32_t instanceCount)
{
    Cmd().DrawIndexed(vertexInput, indexCount, firstIndex, instanceCount);
}
float Renderer::BeginGpuTimer() { return Cmd().BeginGpuTimer(); }
void Renderer::EndGpuTimer() { Cmd().EndGpuTimer(); }

void Renderer::DrawArrays(const std::shared_ptr<VertexInput>& vertexInput, uint32_t vertexCount)
{
    Cmd().DrawArrays(vertexInput, vertexCount);
}

void Renderer::DrawLines(const std::shared_ptr<VertexInput>& vertexInput, uint32_t lineCount)
{
    Cmd().DrawLines(vertexInput, lineCount);
}
