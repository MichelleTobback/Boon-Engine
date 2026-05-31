#include "Core/DynamicLibrary.h"

#include "Core/FileSystem.h"

#ifdef _WIN32
#include <Windows.h>
#else
#include <dlfcn.h>
#endif

namespace Boon
{
    DynamicLibrary::~DynamicLibrary()
    {
        Unload();
    }

    DynamicLibrary::DynamicLibrary(DynamicLibrary&& other) noexcept
    {
        m_Handle = other.m_Handle;
        m_Path = std::move(other.m_Path);

        other.m_Handle = nullptr;
    }

    DynamicLibrary& DynamicLibrary::operator=(DynamicLibrary&& other) noexcept
    {
        if (this != &other)
        {
            Unload();

            m_Handle = other.m_Handle;
            m_Path = std::move(other.m_Path);

            other.m_Handle = nullptr;
        }

        return *this;
    }

    bool DynamicLibrary::Load(const std::filesystem::path& path)
    {
        Unload();

        std::filesystem::path fullPath = path;

        if (fullPath.is_relative())
        {
            fullPath =
                FileSystem::ParentPath(FileSystem::ExecutablePath()) / fullPath;
        }

        fullPath = FileSystem::Normalize(fullPath);

        if (!FileSystem::Exists(fullPath))
            return false;

#ifdef _WIN32
        m_Handle = static_cast<void*>(
            LoadLibraryW(fullPath.wstring().c_str())
            );
#else
        m_Handle = dlopen(fullPath.string().c_str(), RTLD_NOW);
#endif

        if (!m_Handle)
            return false;

        m_Path = fullPath;
        return true;
    }

    void DynamicLibrary::Unload()
    {
        if (!m_Handle)
            return;

#ifdef _WIN32
        FreeLibrary(static_cast<HMODULE>(m_Handle));
#else
        dlclose(m_Handle);
#endif

        m_Handle = nullptr;
        m_Path.clear();
    }

    void* DynamicLibrary::GetSymbol(const char* name) const
    {
        if (!m_Handle || !name)
            return nullptr;

#ifdef _WIN32
        return reinterpret_cast<void*>(
            GetProcAddress(static_cast<HMODULE>(m_Handle), name)
            );
#else
        return dlsym(m_Handle, name);
#endif
    }
}