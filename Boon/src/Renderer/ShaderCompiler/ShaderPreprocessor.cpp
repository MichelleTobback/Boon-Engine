#include "Renderer/ShaderCompiler/ShaderPreprocessor.h"

#include "Core/FileSystem.h"

#include <sstream>

namespace Boon
{
    static std::string TrimLeft(std::string value)
    {
        const size_t first = value.find_first_not_of(" \t\r\n");
        if (first == std::string::npos)
            return {};

        return value.substr(first);
    }

    static std::filesystem::path ResolveSourceDirectory(const std::filesystem::path& sourcePath)
    {
        if (sourcePath.empty())
            return {};

        const std::filesystem::path normalizedPath =
            FileSystem::Normalize(sourcePath);

        if (FileSystem::IsDirectory(normalizedPath))
            return normalizedPath;

        return FileSystem::ParentPath(normalizedPath);
    }

    std::string ShaderPreprocessor::PrepareForPlatform(const std::string& source)
    {
#if defined(BOON_PLATFORM_WEB) || defined(BOON_PLATFORM_ANDROID)
        std::string result = source;

        const size_t versionPos = result.find("#version");

        if (versionPos != std::string::npos)
        {
            const size_t lineEnd = result.find('\n', versionPos);
            const size_t replaceLength =
                lineEnd == std::string::npos
                ? result.size() - versionPos
                : lineEnd - versionPos;

            result.replace(
                versionPos,
                replaceLength,
                "#version 300 es\nprecision highp float;\nprecision highp int;");
        }
        else
        {
            result =
                "#version 300 es\nprecision highp float;\nprecision highp int;\n" +
                result;
        }

        return result;
#else
        return source;
#endif
    }

    std::string ShaderPreprocessor::ResolveIncludes(
        const std::string& source,
        const std::filesystem::path& sourcePath)
    {
        std::unordered_set<std::string> includeStack;

        const std::filesystem::path sourceDirectory =
            ResolveSourceDirectory(sourcePath);

        return ResolveIncludes(source, sourceDirectory, includeStack);
    }

    std::string ShaderPreprocessor::ResolveIncludes(
        const std::string& source,
        const std::filesystem::path& currentDirectory,
        std::unordered_set<std::string>& includeStack)
    {
        std::istringstream input(source);
        std::ostringstream output;

        const std::filesystem::path normalizedCurrentDirectory =
            FileSystem::Normalize(currentDirectory);

        std::string line;
        while (std::getline(input, line))
        {
            std::string includePathString;
            if (!TryParseInclude(line, includePathString))
            {
                output << line << '\n';
                continue;
            }

            const std::filesystem::path includePath =
                ResolveIncludePath(includePathString, normalizedCurrentDirectory);

            const std::filesystem::path normalizedPath =
                FileSystem::Normalize(includePath);

            if (normalizedPath.empty() || !FileSystem::Exists(normalizedPath))
            {
                output << "// Failed to include shader file: " << includePathString << '\n';
                continue;
            }

            const std::string includeKey =
                FileSystem::ToGenericString(normalizedPath);

            if (includeStack.contains(includeKey))
            {
                output << "// Skipped recursive shader include: " << includePathString << '\n';
                continue;
            }

            const std::string includeText =
                FileSystem::ReadText(normalizedPath);

            if (includeText.empty())
            {
                output << "// Failed to read shader include: " << includePathString << '\n';
                continue;
            }

            includeStack.insert(includeKey);

            output << "// Begin include: " << includePathString << '\n';

            output << ResolveIncludes(
                includeText,
                FileSystem::ParentPath(normalizedPath),
                includeStack);

            output << "// End include: " << includePathString << '\n';

            includeStack.erase(includeKey);
        }

        return output.str();
    }

    bool ShaderPreprocessor::TryParseInclude(const std::string& line, std::string& includePath)
    {
        const std::string trimmed = TrimLeft(line);
        constexpr const char* includeToken = "#include";

        if (trimmed.rfind(includeToken, 0) != 0)
            return false;

        const size_t firstQuote = trimmed.find('"');
        const size_t lastQuote = trimmed.find_last_of('"');

        if (firstQuote == std::string::npos || lastQuote == std::string::npos || firstQuote == lastQuote)
            return false;

        includePath = trimmed.substr(firstQuote + 1, lastQuote - firstQuote - 1);
        return !includePath.empty();
    }

    std::filesystem::path ShaderPreprocessor::ResolveIncludePath(
        const std::filesystem::path& includePath,
        const std::filesystem::path& currentDirectory)
    {
        if (includePath.empty())
            return {};

        if (includePath.is_absolute())
            return FileSystem::Normalize(includePath);

        const std::filesystem::path localPath =
            FileSystem::Normalize(currentDirectory / includePath);

        if (FileSystem::Exists(localPath))
            return localPath;

        const std::filesystem::path engineShaderPath =
            FileSystem::Normalize(currentDirectory / "Boon" / includePath.filename());

        if (FileSystem::Exists(engineShaderPath))
            return engineShaderPath;

        return localPath;
    }
}