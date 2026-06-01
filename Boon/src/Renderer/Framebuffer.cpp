#include "Renderer/Framebuffer.h"
#include "Renderer/RHI/RHIContext.h"

using namespace Boon;

std::shared_ptr<Framebuffer> Boon::Framebuffer::Create(const FramebufferDescriptor& spec)
{
    return RHIContext::GetDevice().CreateFramebuffer(spec);
}