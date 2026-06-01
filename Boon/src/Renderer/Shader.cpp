#include "Renderer/Shader.h"
#include "Renderer/RHI/RHIContext.h"

using namespace Boon;

std::shared_ptr<Shader> Boon::Shader::Create(const std::string& vertexSrc, const std::string& fragmentSrc)
{
    return RHIContext::GetDevice().CreateShader(vertexSrc, fragmentSrc);
}