#pragma once
#include "Assets/Importer/AssetImporter.h"
#include "Asset/AnimationControllerAsset.h"
#include "Asset/Runtime/BAssetFile.h"
#include <fstream>

namespace Boon
{
    class AnimationControllerImporter final : public AssetImporter
    {
    public:
        using AssetType = AnimationControllerAsset;
        std::vector<std::string> GetExtensions() const override { return {".banim"}; }

        bool ImportToBAsset(AssetLibrary&, const std::filesystem::path& source,
            const std::filesystem::path& output, AssetMeta& meta) override
        {
            std::ifstream file(source, std::ios::binary | std::ios::ate);
            const auto bytes = file.tellg();
            if (bytes <= 0 || bytes > 1024 * 1024) return false;
            Buffer payload(static_cast<size_t>(bytes));
            if (!file.seekg(0).read(reinterpret_cast<char*>(payload.Data()), bytes)) return false;
            std::unique_ptr<AssetType> graph(AssetSerializer<AssetType>::Load(payload, meta));
            if (!graph) return false;
            meta.dependencies.clear();
            return BAssetFile::Write(output, meta, AssetSerializer<AssetType>::Serialize(graph.get()));
        }
    };
}
