#include "Asset/AssetManifest.h"

#include "Core/FileSystem.h"

#include <nlohmann/json.hpp>

namespace Boon
{
    std::string AssetManifest::NormalizePathKey(const std::filesystem::path& path)
    {
        std::filesystem::path normalized = FileSystem::NormalizeLexical(path);

        std::string key = FileSystem::ToGenericString(normalized);

        while (!key.empty() && key.front() == '/')
            key.erase(key.begin());

        return key;
    }

    void AssetManifest::Add(const AssetManifestEntry& entry)
    {
        if (!entry.IsValid())
            return;

        AssetManifestEntry stored = entry;
        stored.logicalPath = FileSystem::NormalizeLexical(stored.logicalPath);
        stored.runtimePath = FileSystem::NormalizeLexical(stored.runtimePath);

        // Re-registering a moved asset must retire its previous lookup keys.
        Remove(stored.uuid);
        m_ByHandle[stored.uuid] = stored;

        if (!stored.logicalPath.empty())
            m_LogicalPathToHandle[NormalizePathKey(stored.logicalPath)] = stored.uuid;

        if (!stored.runtimePath.empty())
            m_RuntimePathToHandle[NormalizePathKey(stored.runtimePath)] = stored.uuid;
    }

    void AssetManifest::Add(const AssetMeta& meta)
    {
        AssetManifestEntry entry{};
        entry.uuid = meta.uuid;
        entry.type = meta.type;
        entry.logicalPath = meta.sourcePath;
        entry.runtimePath = meta.runtimePath;

        Add(entry);
    }

    bool AssetManifest::Remove(AssetHandle handle)
    {
        auto it = m_ByHandle.find(handle);
        if (it == m_ByHandle.end())
            return false;

        if (!it->second.logicalPath.empty())
        {
            auto key = m_LogicalPathToHandle.find(NormalizePathKey(it->second.logicalPath));
            if (key != m_LogicalPathToHandle.end() && key->second == handle) m_LogicalPathToHandle.erase(key);
        }

        if (!it->second.runtimePath.empty())
        {
            auto key = m_RuntimePathToHandle.find(NormalizePathKey(it->second.runtimePath));
            if (key != m_RuntimePathToHandle.end() && key->second == handle) m_RuntimePathToHandle.erase(key);
        }

        m_ByHandle.erase(it);
        return true;
    }

    const AssetManifestEntry* AssetManifest::Get(AssetHandle handle) const
    {
        auto it = m_ByHandle.find(handle);
        return it == m_ByHandle.end() ? nullptr : &it->second;
    }

    const AssetManifestEntry* AssetManifest::GetByLogicalPath(const std::filesystem::path& path) const
    {
        const std::string key = NormalizePathKey(path);

        auto it = m_LogicalPathToHandle.find(key);
        if (it == m_LogicalPathToHandle.end())
            return nullptr;

        return Get(it->second);
    }

    const AssetManifestEntry* AssetManifest::GetByRuntimePath(const std::filesystem::path& path) const
    {
        const std::string key = NormalizePathKey(path);

        auto it = m_RuntimePathToHandle.find(key);
        if (it == m_RuntimePathToHandle.end())
            return nullptr;

        return Get(it->second);
    }

    bool AssetManifest::Contains(AssetHandle handle) const
    {
        return m_ByHandle.find(handle) != m_ByHandle.end();
    }

    void AssetManifest::Clear()
    {
        m_ByHandle.clear();
        m_LogicalPathToHandle.clear();
        m_RuntimePathToHandle.clear();
    }

    bool AssetManifest::LoadFromFile(const std::filesystem::path& path)
    {
        const std::string text = FileSystem::ReadText(path);
        if (text.empty())
            return false;

        nlohmann::json json{};

        try
        {
            json = nlohmann::json::parse(text);
        }
        catch (...)
        {
            return false;
        }

        if (!json.contains("assets") || !json["assets"].is_array())
            return false;

        Clear();

        for (const auto& item : json["assets"])
        {
            AssetManifestEntry entry{};
            entry.uuid = AssetHandle(item.value("uuid", uint64_t{ 0 }));
            entry.type = static_cast<AssetType>(
                item.value("type", static_cast<uint32_t>(AssetType::None))
                );
            entry.logicalPath = item.value("logicalPath", std::string{});
            entry.runtimePath = item.value("runtimePath", std::string{});

            Add(entry);
        }

        return true;
    }

    bool AssetManifest::SaveToFile(const std::filesystem::path& path) const
    {
        nlohmann::json json{};
        json["version"] = 1;
        json["assets"] = nlohmann::json::array();

        for (const auto& [handle, entry] : m_ByHandle)
        {
            nlohmann::json item{};
            item["uuid"] = static_cast<uint64_t>(entry.uuid);
            item["type"] = static_cast<uint32_t>(entry.type);
            item["logicalPath"] = FileSystem::ToGenericString(entry.logicalPath);
            item["runtimePath"] = FileSystem::ToGenericString(entry.runtimePath);

            json["assets"].push_back(item);
        }

        return FileSystem::WriteText(path, json.dump(4));
    }
}