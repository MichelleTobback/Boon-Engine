#include "Renderer/IndexBuffer.h"
#include "Renderer/RHI/RHIContext.h"

using namespace Boon;

std::shared_ptr<IndexBuffer> Boon::IndexBuffer::Create(uint32_t* indices, uint32_t count)
{
    return RHIContext::GetDevice().CreateIndexBuffer(indices, count);
}