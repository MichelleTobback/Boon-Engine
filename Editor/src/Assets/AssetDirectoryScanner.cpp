#include "Assets/AssetDirectoryScanner.h"
#include "Assets/AssetDatabase.h"
#include "Core/EditorContext.h"
#include <Core/Time.h>
#include <unordered_set>

namespace BoonEditor
{
    AssetDirectoryScanner::AssetDirectoryScanner(EditorContext* context, size_t index, float interval)
        : EditorObject(context), m_AssetRootIndex(index), m_Interval(interval)
    {
        Scan();
    }

    void AssetDirectoryScanner::Update()
    {
        m_Accumulator += GetContext().GetEngineContext().Time->GetDeltaTime();
        if (m_Accumulator >= m_Interval)
        {
            m_Accumulator = 0.f;
            Scan();
        }
    }

    bool AssetDirectoryScanner::ValidPath(const fs::path& key) const
    {
        auto& importer = ServiceLocator::Get<AssetImporterRegistry>();
        if (key.empty() || key.has_root_path() || !importer.HasExtension(key.extension().string())) return false;
        const auto& root = importer.GetAssetRoots().at(m_AssetRootIndex).sourceRoot;
        std::error_code ec;
        auto relative = fs::relative(root / key, root, ec);
        return !ec && !relative.empty() && relative == key && *relative.begin() != ".." &&
            !fs::is_symlink(root / key) && !fs::is_symlink((root / key).string() + ".meta");
    }

    bool AssetDirectoryScanner::Report(const fs::path& key, Status status, AssetHandle id, const std::string& message)
    {
        m_Issues[key.generic_string()] = {status,id,message};
        return false;
    }

    bool AssetDirectoryScanner::Reimport(const fs::path& key)
    {
        auto& db = AssetDatabase::Get();
        auto id = db.GetHandle(key.generic_string());
        try
        {
            if (!ValidPath(key)) return Report(key, Status::Failed, id, "Invalid project path");
            auto& importer = ServiceLocator::Get<AssetImporterRegistry>();
            const auto path = importer.GetAssetRoots()[m_AssetRootIndex].sourceRoot / key;
            if (!fs::is_regular_file(path)) return Report(key,Status::MissingSource,id,"Source missing");
            const auto sidecar = fs::path(path.string()+".meta");
            if (fs::exists(sidecar))
            {
                const auto meta = importer.LoadMeta(path);
                if (!meta.IsValid() || (id.IsValid() && id != meta.uuid))
                    return Report(key,Status::Failed,id,"Metadata has a different or invalid UUID");
                const auto prior = db.GetSourcePath(meta.uuid);
                if (!prior.empty() && prior != path && fs::exists(prior))
                    return Report(key,Status::Failed,id,"Duplicate UUID belongs to " + db.GetPath(meta.uuid).generic_string());
                id = meta.uuid;
            }
            else if (id.IsValid())
            {
                const auto* meta = db.GetLibrary().GetMeta(id);
                if (!meta || db.GetSourcePath(id) != path || !importer.WriteMeta(path,*meta))
                    return Report(key,Status::MissingMeta,id,"Cannot restore original metadata");
            }

            const auto meta = importer.ImportFromRoot(m_AssetRootIndex, path);
            if (!meta.IsValid() || (id.IsValid() && meta.uuid != id))
                return Report(key,Status::Failed,id,"Import failed. Check source and Console.");
            db.RegisterAsset(key.generic_string(),meta.uuid,static_cast<int>(m_AssetRootIndex));
            m_Issues.erase(key.generic_string());
            return true;
        }
        catch (const std::exception& e) { return Report(key,Status::Failed,id,e.what()); }
    }

    bool AssetDirectoryScanner::Restore(const fs::path& key, const fs::path& replacement)
    {
        const auto entry = m_Issues.find(key.generic_string());
        if (entry == m_Issues.end() || entry->second.status != Status::MissingSource ||
            !entry->second.id.IsValid() || !ValidPath(key)) return false;
        const auto id = entry->second.id;
        const auto& root = ServiceLocator::Get<AssetImporterRegistry>().GetAssetRoots()[m_AssetRootIndex];
        auto dest = root.sourceRoot / key;
        std::error_code ec;
        if (replacement.extension() != key.extension() || !fs::is_regular_file(replacement,ec) ||
            !fs::copy_file(replacement,dest,fs::copy_options::none,ec))
            return Report(key,Status::MissingSource,id,"Select a matching file. Existing sources cannot be overwritten.");
        if (Reimport(key)) return true;
        fs::remove(dest,ec);
        return Report(key,Status::MissingSource,id,"Replacement failed to import. Check the source and retry.");
    }

    void AssetDirectoryScanner::Scan() try
    {
        auto& importer = ServiceLocator::Get<AssetImporterRegistry>();
        auto& db = AssetDatabase::Get();
        if (m_AssetRootIndex >= importer.GetAssetRoots().size()) return;
        const auto& root = importer.GetAssetRoots()[m_AssetRootIndex];
        if (!fs::is_directory(root.sourceRoot)) return;

        std::unordered_set<std::string> seen;
        for (const auto& entry : fs::recursive_directory_iterator(root.sourceRoot,fs::directory_options::skip_permission_denied))
        {
            if (!entry.is_regular_file() || entry.is_symlink()) continue;
            const auto& path = entry.path();
            auto key = path.lexically_relative(root.sourceRoot);
            if (key.extension() == ".meta")
            {
                key.replace_extension();
                if (fs::exists(root.sourceRoot / key) || !ValidPath(key)) continue;
                try
                {
                    const auto orphan = importer.LoadMeta(root.sourceRoot / key);
                    if (orphan.IsValid() && !db.Exists(orphan.uuid) && !db.Exists(key.generic_string()))
                    {
                        db.GetLibrary().RegisterMeta(orphan);
                        db.RegisterAsset(key.generic_string(),orphan.uuid,static_cast<int>(m_AssetRootIndex));
                    }
                }
                catch (const std::exception& e) { Report(key,Status::Failed,UUID::Null,e.what()); }
                continue;
            }
            if (!importer.HasExtension(path.extension().string())) continue;
            const auto logical = key.generic_string();
            seen.insert(logical);
            auto id = db.GetHandle(logical);
            if (id.IsValid() && db.GetSourcePath(id) != path) continue;
            if (!id.IsValid() && m_Initial && !fs::exists(path.string()+".meta"))
            {
                if (const auto* prior = db.GetLibrary().GetManifest().GetByLogicalPath(key);
                    prior && fs::is_regular_file(root.runtimeRoot / prior->runtimePath))
                {
                    id = prior->uuid;
                    db.RegisterAsset(logical,id,static_cast<int>(m_AssetRootIndex));
                }
            }
            if (m_Initial || !id.IsValid())
            {
                if (!m_Issues.contains(logical)) Reimport(key);
                continue;
            }
            if (auto issue = m_Issues.find(logical); issue != m_Issues.end() && issue->second.status == Status::Failed)
                continue;
            const auto* meta = db.GetLibrary().GetMeta(id);
            if (!fs::is_regular_file(path.string()+".meta"))
                Report(key,Status::MissingMeta,id,"Metadata missing");
            else if (!meta || !fs::is_regular_file(root.runtimeRoot / meta->runtimePath))
                Report(key,Status::MissingCook,id,"Cooked file missing");
            else if (fs::last_write_time(path) > fs::last_write_time(root.runtimeRoot / meta->runtimePath) ||
                     (m_Issues.contains(logical) && m_Issues.at(logical).status == Status::MissingSource))
                Report(key,Status::Changed,id,"Source changed");
            else if (!m_Issues.contains(logical) || m_Issues.at(logical).status != Status::Changed)
                m_Issues.erase(logical);
        }
        db.ForEachEntry([&](AssetHandle id, const std::string&) {
            const auto& key = db.GetPath(id);
            if (db.GetSourcePath(id) == root.sourceRoot / key && !seen.contains(key.generic_string()) &&
                !fs::is_regular_file(root.sourceRoot / key))
                Report(key,Status::MissingSource,id,"Source missing");
        });
        std::erase_if(m_Issues,[&](const auto& pair) {
            return !seen.contains(pair.first) && !db.Exists(pair.first) && !fs::exists((root.sourceRoot/pair.first).string()+".meta");
        });
        m_Initial = false;
    }
    catch (const std::exception& e) { Report({},Status::Failed,UUID::Null,e.what()); }
}
