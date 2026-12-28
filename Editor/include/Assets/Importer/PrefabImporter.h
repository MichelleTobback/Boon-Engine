#pragma once

#include "Assets/Importer/AssetImporter.h"
#include "Asset/PrefabAsset.h"
#include "Asset/Runtime/BAssetFile.h"
#include <fstream>
#include <memory>

namespace Boon
{
    class PrefabImporter final : public AssetImporter
    {
    public:
        using AssetType = PrefabAsset;

        bool ImportToBAsset(AssetLibrary&, const std::filesystem::path& source, const std::filesystem::path& output, AssetMeta& meta) override
        {
            std::ifstream file(source, std::ios::binary | std::ios::ate);
            const auto bytes = file.tellg();
            if (bytes <= 0 || bytes > 64 * 1024 * 1024) return false;
            Buffer payload(static_cast<size_t>(bytes));
            if (!file.seekg(0).read(reinterpret_cast<char*>(payload.Data()), bytes)) return false;
            std::unique_ptr<PrefabAsset> prefab(AssetSerializer<PrefabAsset>::Load(payload, meta));
            if (!prefab) return false;
            meta.dependencies = prefab->GetDependencies();
            return BAssetFile::Write(output, meta, AssetSerializer<PrefabAsset>::Serialize(prefab.get()));
        }

        std::vector<std::string> GetExtensions() const override { return { ".prefab" }; }
    };
}
