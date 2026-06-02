#pragma once

#include "Renderer/RHI/RHIDevice.h"
#include "Renderer/ShaderCompiler/ShaderReflection.h"
#include "Core/FileSystem.h"

#include <string>
#include <vector>

namespace Boon
{
    struct ShaderBSLCompileOptions
    {
        RHIBackend Backend = RHIBackend::OpenGL;
        FileSystem::Path SourcePath{};
    };

    struct ShaderBSLCompileResult
    {
        bool Success = false;
        std::string Error;

        std::string VertexSource;
        std::string FragmentSource;

        ShaderReflection Reflection;
    };

    class ShaderBSLCompiler final
    {
    public:
        static ShaderBSLCompileResult Compile(const std::string& source, const ShaderBSLCompileOptions& options);
    };
}