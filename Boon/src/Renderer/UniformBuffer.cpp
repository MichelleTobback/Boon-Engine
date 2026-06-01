#include "Renderer/UniformBuffer.h"
#include "Renderer/RHI/RHIContext.h"

using namespace Boon;

std::shared_ptr<UniformBuffer> Boon::UniformBuffer::Create(size_t size, uint32_t binding)
{
    return RHIContext::GetDevice().CreateUniformBuffer(size, binding);
}