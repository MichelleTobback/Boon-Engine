#pragma once

#include <filesystem>
#include <string>
#include <vector>

#include "Asset/Asset.h"
#include "Asset/AssetPack/AssetPack.h"
#include "Asset/AssetRegistry.h"
#include "Core/Memory/Buffer.h"
#include "Core/UUID.h"

namespace Boon
{
    class AssetPackBuilder
    {
    public:
        explicit AssetPackBuilder(const std::filesystem::path& outputPath);
        explicit AssetPackBuilder(const std::string& outputPath);

        void AddAsset(UUID id, AssetType type, const Buffer& data);
        void AddAsset(UUID id, AssetType type, const std::filesystem::path& runtimePath, const Buffer& data);

        bool Build();

    private:
        struct Entry
        {
            UUID id{};
            AssetType type = AssetType::None;
            std::filesystem::path runtimePath{};
            Buffer data{};
        };

    private:
        std::filesystem::path m_OutputPath;
        std::vector<Entry> m_Entries;
    };
}