#include "Core/FileSystem.h"

#include <cstdlib>
#include <fstream>

#if defined(_WIN32)
#include <windows.h>
#elif defined(__linux__)
#include <unistd.h>
#elif defined(__APPLE__)
#include <mach-o/dyld.h>
#endif

namespace Boon
{
    bool FileSystem::Exists(const Path& path)
    {
        std::error_code ec;
        return std::filesystem::exists(path, ec);
    }

    bool FileSystem::IsFile(const Path& path)
    {
        std::error_code ec;
        return std::filesystem::is_regular_file(path, ec);
    }

    bool FileSystem::IsDirectory(const Path& path)
    {
        std::error_code ec;
        return std::filesystem::is_directory(path, ec);
    }

    bool FileSystem::IsAbsolute(const Path& path)
    {
        return path.is_absolute();
    }

    bool FileSystem::CreateFolder(const Path& path)
    {
        std::error_code ec;

        if (std::filesystem::exists(path, ec))
            return std::filesystem::is_directory(path, ec);

        return std::filesystem::create_directory(path, ec);
    }

    bool FileSystem::CreateFolders(const Path& path)
    {
        std::error_code ec;

        if (path.empty())
            return true;

        // A second player may create the shared directory during startup.
        // create_directories also returns false when it already exists.
        return std::filesystem::create_directories(path, ec) ||
               std::filesystem::is_directory(path, ec);
    }

    bool FileSystem::Remove(const Path& path)
    {
        std::error_code ec;

        if (!std::filesystem::exists(path, ec))
            return true;

        std::filesystem::remove_all(path, ec);
        return !ec;
    }

    bool FileSystem::Copy(const Path& from, const Path& to, bool overwrite)
    {
        std::error_code ec;

        if (!Exists(from))
            return false;

        if (to.has_parent_path())
            CreateFolders(to.parent_path());

        auto options = std::filesystem::copy_options::recursive;

        if (overwrite)
            options |= std::filesystem::copy_options::overwrite_existing;
        else
            options |= std::filesystem::copy_options::skip_existing;

        std::filesystem::copy(from, to, options, ec);
        return !ec;
    }

    bool FileSystem::Move(const Path& from, const Path& to, bool overwrite)
    {
        if (!Exists(from))
            return false;

        std::error_code ec;

        if (overwrite && Exists(to))
        {
            std::filesystem::remove_all(to, ec);
            if (ec)
                return false;
        }

        if (to.has_parent_path())
            CreateFolders(to.parent_path());

        ec.clear();
        std::filesystem::rename(from, to, ec);

        if (!ec)
            return true;

        if (!Copy(from, to, overwrite))
            return false;

        return Remove(from);
    }

    Buffer FileSystem::ReadBytes(const Path& path)
    {
        std::ifstream file(path, std::ios::binary | std::ios::ate);
        if (!file)
            return {};

        const std::streamsize size = file.tellg();
        if (size <= 0)
            return {};

        Buffer buffer(static_cast<size_t>(size));

        file.seekg(0, std::ios::beg);
        file.read(reinterpret_cast<char*>(buffer.Data()), size);

        if (!file)
            return {};

        return buffer;
    }

    std::string FileSystem::ReadText(const Path& path)
    {
        std::ifstream file(path, std::ios::binary);
        if (!file)
            return {};

        return std::string(
            std::istreambuf_iterator<char>(file),
            std::istreambuf_iterator<char>()
        );
    }

    bool FileSystem::WriteBytes(const Path& path, const Buffer& buffer)
    {
        return WriteBytes(path, std::span<const uint8_t>(buffer.Data(), buffer.Size()));
    }

    bool FileSystem::WriteBytes(const Path& path, std::span<const uint8_t> data)
    {
        if (path.has_parent_path())
            CreateFolders(path.parent_path());

        std::ofstream file(path, std::ios::binary);
        if (!file)
            return false;

        if (!data.empty())
        {
            file.write(
                reinterpret_cast<const char*>(data.data()),
                static_cast<std::streamsize>(data.size())
            );
        }

        return static_cast<bool>(file);
    }

    bool FileSystem::WriteText(const Path& path, const std::string& text)
    {
        if (path.has_parent_path())
            CreateFolders(path.parent_path());

        std::ofstream file(path, std::ios::binary);
        if (!file)
            return false;

        if (!text.empty())
            file.write(text.data(), static_cast<std::streamsize>(text.size()));

        return static_cast<bool>(file);
    }

    std::vector<FileSystem::Path> FileSystem::ListFiles(const Path& directory, bool recursive)
    {
        std::vector<Path> result;

        std::error_code ec;
        if (!std::filesystem::exists(directory, ec))
            return result;

        if (!std::filesystem::is_directory(directory, ec))
            return result;

        if (recursive)
        {
            for (const auto& entry : std::filesystem::recursive_directory_iterator(directory, ec))
            {
                if (ec)
                    break;

                if (entry.is_regular_file(ec))
                    result.emplace_back(entry.path());
            }
        }
        else
        {
            for (const auto& entry : std::filesystem::directory_iterator(directory, ec))
            {
                if (ec)
                    break;

                if (entry.is_regular_file(ec))
                    result.emplace_back(entry.path());
            }
        }

        return result;
    }

    FileSystem::Path FileSystem::CurrentWorkingDirectory()
    {
        std::error_code ec;
        return std::filesystem::current_path(ec);
    }

    FileSystem::Path FileSystem::ExecutablePath()
    {
#if defined(_WIN32)

        std::wstring buffer;
        buffer.resize(MAX_PATH);

        DWORD size = GetModuleFileNameW(nullptr, buffer.data(), static_cast<DWORD>(buffer.size()));

        while (size == buffer.size())
        {
            buffer.resize(buffer.size() * 2);
            size = GetModuleFileNameW(nullptr, buffer.data(), static_cast<DWORD>(buffer.size()));
        }

        if (size == 0)
            return {};

        buffer.resize(size);
        return Path(buffer);

#elif defined(__linux__)

        char buffer[4096];
        ssize_t size = readlink("/proc/self/exe", buffer, sizeof(buffer) - 1);

        if (size <= 0)
            return {};

        buffer[size] = '\0';
        return Path(buffer);

#elif defined(__APPLE__)

        char buffer[4096];
        uint32_t size = sizeof(buffer);

        if (_NSGetExecutablePath(buffer, &size) != 0)
            return {};

        std::error_code ec;
        return std::filesystem::canonical(buffer, ec);

#else

        return {};

#endif
    }

    FileSystem::Path FileSystem::UserDataPath()
    {
#if defined(_WIN32)

        wchar_t* appData = nullptr;
        size_t len = 0;

        if (_wdupenv_s(&appData, &len, L"APPDATA") != 0 || !appData)
            return CurrentWorkingDirectory() / "Boon";

        Path path = Path(appData) / "Boon";
        free(appData);

        return path;

#elif defined(__ANDROID__)

        return CurrentWorkingDirectory() / "Boon";

#elif defined(__EMSCRIPTEN__)

        return Path("/persistent");

#else

        const char* xdgDataHome = std::getenv("XDG_DATA_HOME");
        if (xdgDataHome && xdgDataHome[0] != '\0')
            return Path(xdgDataHome) / "Boon";

        const char* home = std::getenv("HOME");
        if (home && home[0] != '\0')
            return Path(home) / ".local" / "share" / "Boon";

        return CurrentWorkingDirectory() / "Boon";

#endif
    }

    FileSystem::Path FileSystem::TempPath()
    {
        std::error_code ec;
        return std::filesystem::temp_directory_path(ec);
    }

    FileSystem::Path FileSystem::AssetsPath()
    {
        return CurrentWorkingDirectory() / "Assets";
    }

    FileSystem::Path FileSystem::Normalize(const Path& path)
    {
        if (path.empty())
            return {};

        std::error_code ec;

        Path result = path.lexically_normal();

        if (std::filesystem::exists(result, ec))
        {
            Path canonical = std::filesystem::weakly_canonical(result, ec);

            if (!ec)
                result = canonical;
        }

        return result.lexically_normal();
    }

    FileSystem::Path FileSystem::NormalizeLexical(const Path& path)
    {
        if (path.empty())
            return {};

        return path.lexically_normal();
    }

    FileSystem::Path FileSystem::Absolute(const Path& path)
    {
        if (path.empty())
            return {};

        std::error_code ec;

        Path result = std::filesystem::absolute(path, ec);

        if (ec)
            return path.lexically_normal();

        return result.lexically_normal();
    }

    FileSystem::Path FileSystem::Relative(const Path& path, const Path& root)
    {
        if (path.empty())
            return {};

        std::error_code ec;

        Path result = std::filesystem::relative(path, root, ec);

        if (!ec)
            return result.lexically_normal();

        return path.lexically_normal();
    }

    FileSystem::Path FileSystem::ParentPath(const Path& path)
    {
        if (path.empty())
            return {};

        return path.parent_path();
    }

    std::string FileSystem::ToGenericString(const Path& path)
    {
        return path.generic_string();
    }

    uint64_t FileSystem::LastWriteTime(const Path& path)
    {
        std::error_code ec;

        const auto fileTime = std::filesystem::last_write_time(path, ec);

        if (ec)
            return 0;

        const auto systemTime = std::chrono::time_point_cast<std::chrono::system_clock::duration>(fileTime
                - decltype(fileTime)::clock::now()
                + std::chrono::system_clock::now());

        return static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(systemTime.time_since_epoch()).count());
    }

    bool FileSystem::Equivalent(const Path& a, const Path& b)
    {
        std::error_code ec;

        return std::filesystem::equivalent(a, b, ec);
    }
}
