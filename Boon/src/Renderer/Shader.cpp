#include "Renderer/Shader.h"
#include "Renderer/RHI/RHIContext.h"

using namespace Boon;

std::shared_ptr<Shader> Boon::Shader::Create(const std::string& vertexSrc, const std::string& fragmentSrc, const ShaderReflection& reflection)
{
    return RHIContext::GetDevice().CreateShader(vertexSrc, fragmentSrc, reflection);
}