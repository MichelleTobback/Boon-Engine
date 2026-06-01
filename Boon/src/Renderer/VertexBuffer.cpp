#include "Renderer/VertexBuffer.h"
#include "Renderer/RHI/RHIContext.h"

using namespace Boon;

std::shared_ptr<VertexBuffer> Boon::VertexBuffer::Create(float* vertices, uint32_t size)
{
    return RHIContext::GetDevice().CreateVertexBuffer(vertices, size);
}

std::shared_ptr<VertexBuffer> Boon::VertexBuffer::Create(uint32_t size)
{
    return RHIContext::GetDevice().CreateVertexBuffer(size);
}
