#pragma once

#include "Asset/Runtime/BAssetFile.h"
#include "Asset/Source/IAssetSource.h"
#include "Core/FileSystem.h"

#include <filesystem>
#include <utility>

namespace Boon
{
    class FolderAssetSource final : public IAssetSource
    {
    public:
        explicit FolderAssetSource(std::filesystem::path root)
            : m_Root(FileSystem::Normalize(std::move(root)))
        {
        }

        bool Read(const std::filesystem::path& runtimePath, Buffer& outPayload, AssetMeta& outMeta) override
        {
            const std::filesystem::path fullPath = Resolve(runtimePath);
            if (fullPath.empty())
                return false;

            if (!BAssetFile::Read(fullPath, outMeta, outPayload))
                return false;

            outMeta.runtimePath = FileSystem::NormalizeLexical(runtimePath);
            return true;
        }

        bool Read(AssetHandle, Buffer&, AssetMeta&) override
        {
            // Loose runtime files are path-addressed. Handle loading is done through AssetManifest.
            return false;
        }

        const std::filesystem::path& GetRoot() const
        {
            return m_Root;
        }

    private:
        std::filesystem::path Resolve(const std::filesystem::path& path) const
        {
            if (path.empty())
                return {};

            std::filesystem::path candidate;

            if (FileSystem::IsAbsolute(path))
                candidate = FileSystem::Normalize(path);
            else
                candidate = FileSystem::Normalize(m_Root / path);

            return FileSystem::Exists(candidate) ? candidate : std::filesystem::path{};
        }

    private:
        std::filesystem::path m_Root;
    };
}