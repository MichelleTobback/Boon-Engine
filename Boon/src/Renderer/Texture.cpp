#include "Renderer/Texture.h"
#include "Renderer/RHI/RHIContext.h"

using namespace Boon;

std::shared_ptr<Texture2D> Boon::Texture2D::Create(const TextureDescriptor& descriptor)
{
    return RHIContext::GetDevice().CreateTexture2D(descriptor);
}