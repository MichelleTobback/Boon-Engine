#pragma once

#include "Core/Memory/Buffer.h"

#include <filesystem>
#include <span>
#include <string>
#include <vector>

namespace Boon
{
    class FileSystem
    {
    public:
        using Path = std::filesystem::path;

        static bool Exists(const Path& path);
        static bool IsFile(const Path& path);
        static bool IsDirectory(const Path& path);
        static bool IsAbsolute(const Path& path);

        static bool CreateFolder(const Path& path);
        static bool CreateFolders(const Path& path);

        static bool Remove(const Path& path);
        static bool Copy(const Path& from, const Path& to, bool overwrite = true);
        static bool Move(const Path& from, const Path& to, bool overwrite = true);

        static Buffer ReadBytes(const Path& path);
        static std::string ReadText(const Path& path);

        static bool WriteBytes(const Path& path, const Buffer& buffer);
        static bool WriteBytes(const Path& path, std::span<const uint8_t> data);
        static bool WriteText(const Path& path, const std::string& text);

        static std::vector<Path> ListFiles(const Path& directory, bool recursive = false);

        static Path CurrentWorkingDirectory();
        static Path ExecutablePath();

        static Path UserDataPath();
        static Path TempPath();
        static Path AssetsPath();

        static Path Normalize(const Path& path);
        static Path NormalizeLexical(const Path& path);
        static Path Absolute(const Path& path);
        static Path Relative(const Path& path, const Path& root);
        static Path ParentPath(const Path& path);
        static std::string ToGenericString(const Path& path);
        static uint64_t LastWriteTime(const Path& path);
        static bool Equivalent(const Path& a, const Path& b);
    };
}