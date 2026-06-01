#include "Renderer/VertexInput.h"
#include "Renderer/RHI/RHIContext.h"

using namespace Boon;

std::shared_ptr<VertexInput> Boon::VertexInput::Create()
{
    return RHIContext::GetDevice().CreateVertexInput();
}