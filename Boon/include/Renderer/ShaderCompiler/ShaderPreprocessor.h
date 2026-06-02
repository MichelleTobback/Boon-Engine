#pragma once

#include <filesystem>
#include <string>
#include <unordered_set>

namespace Boon
{
    class ShaderPreprocessor
    {
    public:
        static std::string PrepareForPlatform(const std::string& source);
        static std::string ResolveIncludes(
            const std::string& source,
            const std::filesystem::path& sourcePath);

    private:
        static std::string ResolveIncludes(
            const std::string& source,
            const std::filesystem::path& currentDirectory,
            std::unordered_set<std::string>& includeStack);

        static bool TryParseInclude(
            const std::string& line,
            std::string& includePath);

        static std::filesystem::path ResolveIncludePath(
            const std::filesystem::path& includePath,
            const std::filesystem::path& currentDirectory);
    };
}