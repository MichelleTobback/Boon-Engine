#pragma once
#include "Core/EditorObject.h"
#include <filesystem>
#include <map>
#include <string>
#include "Core/UUID.h"
#include "Asset/AssetLibrary.h"
#include "Assets/Importer/AssetImporterRegistry.h"

namespace fs = std::filesystem;

using namespace Boon;

namespace BoonEditor
{
    class AssetDirectoryScanner final : public EditorObject
    {
    public:
        AssetDirectoryScanner(EditorContext* context, size_t assetRootIndex, float interval);

        void Update() override;

        void Scan();

        enum class Status { Changed, MissingSource, MissingMeta, MissingCook, Failed };
        struct Issue
        {
            Status status;
            AssetHandle id{0};
            std::string message;
        };
        const auto& Issues() const { return m_Issues; }
        bool Reimport(const fs::path& logical);
        bool Restore(const fs::path& logical, const fs::path& replacement);

    private:
        std::map<std::string, Issue> m_Issues;
        bool m_Initial = true;
        bool Report(const fs::path& key, Status status, AssetHandle id, const std::string& message);
        bool ValidPath(const fs::path& key) const;

    private:
        size_t m_AssetRootIndex;
        float m_Interval;
        float m_Accumulator{};
    };
}
