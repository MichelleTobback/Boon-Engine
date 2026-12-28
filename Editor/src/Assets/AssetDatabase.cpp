#include "Assets/AssetDatabase.h"
#include "Asset/Assets.h"

#include <algorithm>
#include <unordered_set>
#include <BoonDebug/Logger.h>
#include <system_error>

namespace BoonEditor
{
    namespace Utils
    {
        static inline std::string NormalizePath(std::string path)
        {
            // Replace backslashes with forward slashes
            std::replace(path.begin(), path.end(), '\\', '/');

            // Remove duplicate slashes ("//")
            while (path.find("//") != std::string::npos)
                path = path.replace(path.find("//"), 2, "/");

            // Remove trailing slash (optional)
            if (path.size() > 1 && path.back() == '/')
                path.pop_back();

            return path;
        }
    }

    namespace
    {
        static std::filesystem::path MetaPath(const std::filesystem::path& path)
        {
            return std::filesystem::path(path.string() + ".meta");
        }

        static bool IsInsideRoot(
            const std::filesystem::path& path,
            const std::filesystem::path& root,
            std::filesystem::path& outRelative)
        {
            std::error_code ec;
            outRelative = std::filesystem::relative(path, root, ec);

            if (ec || outRelative.empty())
                return false;

            const std::string rel = outRelative.generic_string();
            return rel != "." && !outRelative.is_absolute() && *outRelative.begin() != "..";
        }

        static std::filesystem::path MakeUniquePath(std::filesystem::path path)
        {
            if (!std::filesystem::exists(path))
                return path;

            const auto parent = path.parent_path();
            const auto stem = path.stem().string();
            const auto ext = path.extension().string();

            int index = 1;

            do
            {
                path = parent / (stem + "_" + std::to_string(index) + ext);
                ++index;
            } while (std::filesystem::exists(path));

            return path;
        }
    }

    AssetDatabase& AssetDatabase::Get()
    {
        static AssetDatabase instance;
        return instance;
    }

    AssetDatabase::AssetDatabase()
    {
        
    }

    void AssetDatabase::Init(AssetLibrary& assetLib)
    {
        m_pAssetLib = &assetLib;
        m_DefaultTextures[AssetType::Texture] = assetLib.Load<Texture2DAsset>("Icons/Assets/texture_icon.png");
        m_DefaultTextures[AssetType::SpriteAtlas] = assetLib.Load<Texture2DAsset>("Icons/Assets/sprite_atlas_icon.png");
        m_DefaultTextures[AssetType::Tilemap] = assetLib.Load<Texture2DAsset>("Icons/Assets/sprite_atlas_icon.png");
        m_DefaultTextures[AssetType::Shader] = assetLib.Load<Texture2DAsset>("Icons/Assets/shader_icon.png");
        m_DefaultTextures[AssetType::Scene] = assetLib.Load<Texture2DAsset>("Icons/Assets/scene_icon.png");
    }

    void AssetDatabase::RegisterAsset(const std::string& path, AssetHandle handle, int rootIndex)
    {
        std::string cleanPath = Utils::NormalizePath(path);
        if (!handle.IsValid()) return;
        if (auto old = m_HandleToPath.find(handle); old != m_HandleToPath.end())
            m_PathToHandle.erase(old->second.Path.generic_string());
        m_HandleToPath[handle].Path = cleanPath;
        m_HandleToPath[handle].Root = rootIndex;
        m_PathToHandle[cleanPath] = handle;
        m_Dirty = true;
    }

    AssetHandle AssetDatabase::GetHandle(const std::string& path) const
    {
        if (auto it = m_PathToHandle.find(Utils::NormalizePath(path)); it != m_PathToHandle.end())
            return it->second;
        return UUID::Null;
    }

    const std::filesystem::path& AssetDatabase::GetPath(AssetHandle handle) const
    {
        static const std::filesystem::path empty{};

        if (auto it = m_HandleToPath.find(handle); it != m_HandleToPath.end())
            return it->second.Path;

        return empty;
    }

    std::filesystem::path AssetDatabase::GetSourcePath(AssetHandle handle) const
    {
        auto it = m_HandleToPath.find(handle);
        return it == m_HandleToPath.end() ? fs::path{} : it->second.SourcePath();
    }

    void AssetDatabase::Remove(AssetHandle asset)
    {
        if (!asset.IsValid())
            return;

        auto it = m_HandleToPath.find(asset);
        if (it == m_HandleToPath.end())
            return;

        const DatabasePath storedPath = it->second;
        fs::path relative;
        const auto& projectRoots = ServiceLocator::Get<AssetImporterRegistry>().GetAssetRoots();
        if (storedPath.Root != 0 || projectRoots.empty() || storedPath.Path == m_StartupScene ||
            !IsInsideRoot(storedPath.SourcePath(), projectRoots.front().sourceRoot, relative))
        { Fail("Cannot delete a protected asset"); return; }

        const std::filesystem::path logicalPath = storedPath.Path.lexically_normal();
        const std::filesystem::path sourcePath = storedPath.SourcePath().lexically_normal();

        AssetMeta meta{};

        if (std::filesystem::exists(MetaPath(sourcePath)))
            meta = ServiceLocator::Get<AssetImporterRegistry>().LoadMeta(sourcePath);
        else if (const AssetMeta* registeredMeta = m_pAssetLib->GetMeta(asset))
            meta = *registeredMeta;

        std::error_code ec;

        if (std::filesystem::exists(sourcePath))
            std::filesystem::remove(sourcePath, ec);

        if (std::filesystem::exists(MetaPath(sourcePath)))
            std::filesystem::remove(MetaPath(sourcePath), ec);

        if (meta.IsValid() && !meta.runtimePath.empty())
        {
            const auto& roots = ServiceLocator::Get<AssetImporterRegistry>().GetAssetRoots();

            if (storedPath.Root >= 0 && storedPath.Root < static_cast<int>(roots.size()))
            {
                const std::filesystem::path runtimePath =
                    (roots[storedPath.Root].runtimeRoot / meta.runtimePath).lexically_normal();

                if (IsInsideRoot(runtimePath, roots[storedPath.Root].runtimeRoot, relative) && runtimePath.extension() == ".basset" && std::filesystem::exists(runtimePath))
                    std::filesystem::remove(runtimePath, ec);
            }
        }

        m_PathToHandle.erase(Utils::NormalizePath(logicalPath.generic_string()));
        m_HandleToPath.erase(asset);

        AssetLibrary& assets = *m_pAssetLib;
        assets.GetRegistry().Remove(asset);
        assets.GetManifest().Remove(asset);
        assets.ClearCache();

        const auto& roots = ServiceLocator::Get<AssetImporterRegistry>().GetAssetRoots();

        if (storedPath.Root >= 0 && storedPath.Root < static_cast<int>(roots.size()))
        {
            AssetManifest manifest{};

            for (const auto& [handle, path] : m_HandleToPath)
            {
                if (path.Root != storedPath.Root)
                    continue;

                const AssetMeta* entryMeta = assets.GetMeta(handle);
                if (entryMeta && entryMeta->IsValid())
                    manifest.Add(*entryMeta);
            }

            manifest.SaveToFile(roots[storedPath.Root].manifestPath);
        }

        m_Dirty = true;
    }


    void AssetDatabase::RemoveRecursively(const std::filesystem::path& folder)
    {
        m_LastError.clear();
        fs::path rel;
        const auto& roots = ServiceLocator::Get<AssetImporterRegistry>().GetAssetRoots();
        if (roots.empty() || !IsInsideRoot(folder, roots.front().sourceRoot, rel) || fs::is_symlink(folder) ||
            (!m_StartupScene.empty() && IsInsideRoot(roots.front().sourceRoot / m_StartupScene, folder, rel)))
        { Fail("Cannot delete this folder"); return; }
        std::vector<AssetHandle> toRemove;

        const auto folderPath =
            folder.lexically_normal().generic_string();

        for (const auto& [handle, path] : m_HandleToPath)
        {
            const auto assetPath =
                path.SourcePath().lexically_normal().generic_string();

            std::error_code relEc;
            const auto rel = fs::relative(assetPath, folderPath, relEc);
            if (!relEc && !rel.empty() && rel.generic_string() != ".." && !rel.generic_string().starts_with(".."))
                toRemove.push_back(handle);
        }

        for (AssetHandle handle : toRemove)
            Remove(handle);

        std::error_code ec;
        std::filesystem::remove_all(folder, ec);

        m_Dirty = true;
    }

    bool AssetDatabase::Fail(std::string message)
    {
        m_LastError = std::move(message);
        BOON_LOG_ERROR("Asset operation failed: {}", m_LastError);
        return false;
    }

    static bool ValidName(const std::string& name)
    {
        return !name.empty() && name.back() != '.' && name.back() != ' ' &&
            name.find_first_of("<>:\"/\\|?*") == std::string::npos;
    }

    AssetHandle AssetDatabase::Move(const fs::path& from, const fs::path& to)
    {
        const auto& roots = ServiceLocator::Get<AssetImporterRegistry>().GetAssetRoots();
        if (roots.empty()) return UUID::Null;
        const auto path = (roots.front().sourceRoot / from).lexically_normal();
        fs::path rel;
        if (!IsInsideRoot(path, roots.front().sourceRoot, rel))
        {
            Fail("Source is outside project assets");
            return UUID::Null;
        }
        const auto id = GetHandle(rel.generic_string());
        return Relocate(path, to, false) ? id : UUID::Null;
    }

    void AssetDatabase::MoveRecursively(const fs::path& from, const fs::path& to)
    {
        Relocate(from, to, true);
    }

    bool AssetDatabase::Relocate(const fs::path& from, const fs::path& to, bool folder) try
    {
        m_LastError.clear();
        auto& importer = ServiceLocator::Get<AssetImporterRegistry>();
        if (importer.GetAssetRoots().empty()) return Fail("No project is open");
        const auto& root = importer.GetAssetRoots().front().sourceRoot;
        const auto source = (root / from).lexically_normal();
        const auto dest = (root / to).lexically_normal();
        fs::path oldKey, newKey;
        if (!IsInsideRoot(source, root, oldKey) || !IsInsideRoot(dest, root, newKey) ||
            fs::is_symlink(source) || fs::is_symlink(dest) || !ValidName(dest.filename().string()))
            return Fail("Select a valid path inside the project Assets folder");
        if (fs::exists(dest) || fs::exists(MetaPath(dest)) || Exists(newKey.generic_string()))
            return Fail("Destination or its metadata already exists");
        fs::path relative;
        if (folder ? (!fs::is_directory(source) || IsInsideRoot(dest, source, relative)) :
            (!fs::is_regular_file(source) || source.extension() != dest.extension()))
            return Fail("Invalid destination or source type");
        for (const auto& part : oldKey)
            if (part.extension() == ".materials") return Fail("Move generated assets with their model");
        for (const auto& part : newKey)
            if (part.extension() == ".materials") return Fail("This folder is managed by the model importer");

        const fs::path companion(source.string() + ".materials"), newCompanion(dest.string() + ".materials");
        const bool bundle = !folder && fs::is_directory(companion);
        if (bundle && (fs::exists(newCompanion) || fs::is_symlink(companion)))
            return Fail("Cannot move the model's material folder");
        struct Change { AssetMeta before, after; };
        std::vector<Change> changes;
        std::unordered_set<std::string> moved;
        for (const auto& [id, record] : m_HandleToPath)
        {
            if (record.Root != 0) continue;
            const auto path = record.SourcePath();
            fs::path next;
            if (folder && IsInsideRoot(path, source, relative)) next = dest / relative;
            else if (!folder && path == source) next = dest;
            else if (bundle && IsInsideRoot(path, companion, relative)) next = newCompanion / relative;
            else continue;
            if (record.Path == m_StartupScene) return Fail("Change the project startup scene first");
            auto meta = importer.LoadMeta(path);
            if (!meta.IsValid() || meta.uuid != id || !fs::is_regular_file(path) || fs::is_symlink(MetaPath(path)))
                return Fail("Repair the source and metadata before moving " + record.Path.generic_string());
            if (!folder && meta.type == AssetType::Mesh && source.parent_path() != dest.parent_path() &&
                source.extension() != ".glb")
                return Fail("Move the containing folder to preserve relative model resources");
            auto changed = meta;
            changed.sourcePath = next.lexically_relative(root);
            changes.push_back({meta, changed});
            moved.insert(record.Path.generic_string());
        }
        if (!folder && !moved.contains(oldKey.generic_string())) return Fail("Unregistered source asset");

        // Legacy atlases and tilemaps store literal logical paths, unlike AssetRef fields.
        for (const auto& [id, record] : m_HandleToPath)
        {
            const auto* meta = m_pAssetLib->GetMeta(id);
            if (!meta || (meta->type != AssetType::SpriteAtlas && meta->type != AssetType::Tilemap)) continue;
            std::ifstream input(record.SourcePath());
            if (!input) return Fail("Cannot check legacy asset references");
            auto doc = nlohmann::json::parse(input);
            const auto key = meta->type == AssetType::SpriteAtlas ? "texture" : "atlas";
            if (moved.contains(Utils::NormalizePath(doc.value(key, std::string{}))))
                return Fail("Update the path reference in " + record.Path.generic_string() + " first");
        }

        fs::create_directories(dest.parent_path());
        std::vector<std::pair<fs::path, fs::path>> operations{{source, dest}};
        if (!folder) operations.emplace_back(MetaPath(source), MetaPath(dest));
        if (bundle) operations.emplace_back(companion, newCompanion);
        size_t completed = 0, written = 0;
        try
        {
            for (const auto& [a,b] : operations) { fs::rename(a,b); ++completed; }
            for (const auto& change : changes)
            {
                if (!importer.WriteMeta(root / change.after.sourcePath, change.after))
                    throw std::runtime_error("Cannot update the moved metadata");
                ++written;
                m_pAssetLib->RegisterMeta(change.after);
            }
            if (!RebuildAndSaveManifestForRoot(0)) throw std::runtime_error("Cannot publish project manifest");
        }
        catch (const std::exception& e)
        {
            bool restored = true;
            while (written)
            {
                const auto& change = changes[--written];
                m_pAssetLib->RegisterMeta(change.before);
                restored &= importer.WriteMeta(root / change.after.sourcePath, change.before);
            }
            while (completed)
            {
                const auto& [a,b] = operations[--completed];
                std::error_code ec;
                fs::rename(b,a,ec);
                restored &= !ec;
            }
            return Fail(restored ? e.what() : "Rollback incomplete. Verify source files and metadata.");
        }
        for (const auto& change : changes)
            RegisterAsset(change.after.sourcePath.generic_string(), change.after.uuid, 0);
        MarkDirty();
        return true;
    }
    catch (const std::exception& e) { return Fail(e.what()); }

    AssetHandle AssetDatabase::Rename(const fs::path& from, const std::string& name)
    {
        if (!ValidName(name)) { Fail("Invalid filename"); return UUID::Null; }
        auto filename = fs::path(name);
        if (filename.extension() != from.extension()) filename += from.extension();
        return Move(from, from.parent_path() / filename);
    }

    AssetHandle AssetDatabase::Rename(AssetHandle id, const std::string& name)
    {
        return Rename(GetSourcePath(id), name);
    }

    void AssetDatabase::RenameFolder(const fs::path& from, const std::string& name)
    {
        if (!ValidName(name)) { Fail("Invalid folder name"); return; }
        MoveRecursively(from, from.parent_path() / name);
    }

    AssetHandle AssetDatabase::Copy(AssetHandle asset, const std::filesystem::path& to)
    {
        if (!asset.IsValid())
            return UUID::Null;

        auto it = m_HandleToPath.find(asset);
        if (it == m_HandleToPath.end())
            return UUID::Null;

        const DatabasePath sourceRecord = it->second;

        const std::filesystem::path sourcePath =
            sourceRecord.SourcePath().lexically_normal();

        if (!std::filesystem::exists(sourcePath))
            return UUID::Null;

        const auto& roots =
            ServiceLocator::Get<AssetImporterRegistry>().GetAssetRoots();

        if (sourceRecord.Root < 0 || sourceRecord.Root >= static_cast<int>(roots.size()))
            return UUID::Null;

        int targetRootIndex = sourceRecord.Root;
        std::filesystem::path targetSourcePath;

        if (to.is_absolute())
        {
            std::filesystem::path relative;

            bool foundRoot = false;

            for (size_t i = 0; i < roots.size(); ++i)
            {
                if (IsInsideRoot(to.lexically_normal(), roots[i].sourceRoot, relative))
                {
                    targetRootIndex = static_cast<int>(i);
                    foundRoot = true;
                    break;
                }
            }

            if (!foundRoot)
                return UUID::Null;

            targetSourcePath = to.lexically_normal();
        }
        else
        {
            targetSourcePath =
                (roots[targetRootIndex].sourceRoot / to).lexically_normal();
        }

        if (std::filesystem::exists(targetSourcePath) &&
            std::filesystem::is_directory(targetSourcePath))
        {
            targetSourcePath /= sourcePath.filename();
        }

        if (!targetSourcePath.has_extension())
            targetSourcePath.replace_extension(sourcePath.extension());

        fs::path checked;
        if (targetRootIndex != 0 || !IsInsideRoot(targetSourcePath, roots.front().sourceRoot, checked)) return UUID::Null;
        targetSourcePath = MakeUniquePath(targetSourcePath);
        if (fs::exists(MetaPath(targetSourcePath))) return UUID::Null;

        std::filesystem::create_directories(targetSourcePath.parent_path());
        AssetDatabase::Get().MarkDirty();

        std::error_code ec;
        std::filesystem::copy_file(sourcePath, targetSourcePath, ec);

        if (ec)
            return UUID::Null;

        AssetMeta sourceMeta =
            ServiceLocator::Get<AssetImporterRegistry>().LoadMeta(sourcePath);

        if (sourceMeta.IsValid())
        {
            std::filesystem::path logicalPath;

            if (!IsInsideRoot(targetSourcePath, roots[targetRootIndex].sourceRoot, logicalPath))
                return UUID::Null;

            AssetMeta copiedMeta = sourceMeta;
            copiedMeta.uuid = UUID();
            copiedMeta.sourcePath = logicalPath.lexically_normal();
            copiedMeta.runtimePath =
                AssetImporterRegistry::ToRuntimePath(copiedMeta.sourcePath, copiedMeta.uuid);

            ServiceLocator::Get<AssetImporterRegistry>().WriteMeta(targetSourcePath, copiedMeta);
        }

        AssetMeta imported =
            ServiceLocator::Get<AssetImporterRegistry>().ImportFromRoot(
                static_cast<size_t>(targetRootIndex),
                targetSourcePath);

        if (!imported.IsValid())
            return UUID::Null;

        RegisterAsset(
            imported.sourcePath.generic_string(),
            imported.uuid,
            targetRootIndex);

        m_Dirty = true;
        return imported.uuid;
    }

    void AssetDatabase::Remove(const std::filesystem::path& path)
    {
        const std::string normalized = Utils::NormalizePath(path.generic_string());

        AssetHandle handle = GetHandle(normalized);

        if (!handle.IsValid())
        {
            const std::filesystem::path query = path.lexically_normal();

            for (const auto& [candidateHandle, candidatePath] : m_HandleToPath)
            {
                if (Utils::NormalizePath(candidatePath.Path.generic_string()) == normalized ||
                    Utils::NormalizePath(candidatePath.SourcePath().generic_string()) == normalized ||
                    Utils::NormalizePath(candidatePath.FullPath().generic_string()) == normalized)
                {
                    handle = candidateHandle;
                    break;
                }
            }
        }

        Remove(handle);
    }

    AssetHandle AssetDatabase::Copy(
        const std::filesystem::path& from,
        const std::filesystem::path& to)
    {
        const std::string normalized = Utils::NormalizePath(from.generic_string());

        AssetHandle handle = GetHandle(normalized);

        if (!handle.IsValid())
        {
            for (const auto& [candidateHandle, candidatePath] : m_HandleToPath)
            {
                if (Utils::NormalizePath(candidatePath.Path.generic_string()) == normalized ||
                    Utils::NormalizePath(candidatePath.SourcePath().generic_string()) == normalized ||
                    Utils::NormalizePath(candidatePath.FullPath().generic_string()) == normalized)
                {
                    handle = candidateHandle;
                    break;
                }
            }
        }

        return Copy(handle, to);
    }

    std::vector<AssetHandle> AssetDatabase::CopyRecursively(
        const std::filesystem::path& from,
        const std::filesystem::path& to)
    {
        std::vector<AssetHandle> copied;

        if (!std::filesystem::exists(from) || !std::filesystem::is_directory(from))
            return copied;

        fs::path relative;
        if (from == to || IsInsideRoot(to, from, relative)) return copied;
        for (const auto& entry : std::filesystem::recursive_directory_iterator(from))
        {
            if (!entry.is_regular_file())
                continue;

            const auto src = entry.path();

            if (src.extension() == ".meta")
                continue;

            const auto rel = std::filesystem::relative(src, from);
            const auto dst = to / rel;

            AssetHandle newHandle = Copy(src, dst);

            if (newHandle.IsValid())
                copied.push_back(newHandle);
        }

        m_Dirty = true;
        return copied;
    }
    bool AssetDatabase::Exists(AssetHandle handle) const
    {
        return m_HandleToPath.find(handle) != m_HandleToPath.end();
    }

    bool AssetDatabase::Exists(const std::string& path) const
    {
        return m_PathToHandle.find(Utils::NormalizePath(path)) != m_PathToHandle.end();
    }

    void AssetDatabase::Clear()
    {
        m_HandleToPath.clear();
        m_PathToHandle.clear();
    }

    void AssetDatabase::ForEachEntry(const std::function<void(AssetHandle, const std::string&)>& fn)
    {
        for (const auto& [handle, path] : m_HandleToPath)
        {
            fn(handle, path.Path.string());
        }
    }

    AssetRef<Texture2DAsset> AssetDatabase::GetThumbnail(AssetHandle handle) const
    {
        const AssetMeta* meta = m_pAssetLib->GetMeta(handle);
        if (!meta)
            return AssetRef<Texture2DAsset>();

        if (meta->type == AssetType::Texture)
        {
            const std::filesystem::path& sourcePath = GetPath(handle);
            if (!sourcePath.empty())
                return m_pAssetLib->Load<Texture2DAsset>(sourcePath);

            return AssetRef<Texture2DAsset>();
        }

        auto loadDefault = [this](AssetType type, const std::string& path) -> AssetRef<Texture2DAsset>
            {
                auto it = m_DefaultTextures.find(type);
                if (it != m_DefaultTextures.end() && it->second.IsValid())
                    return it->second;

                AssetRef<Texture2DAsset> ref = m_pAssetLib->Load<Texture2DAsset>(path);
                m_DefaultTextures[type] = ref;
                return ref;
            };

        switch (meta->type)
        {
        case AssetType::SpriteAtlas:
            return loadDefault(AssetType::SpriteAtlas, "Icons/Assets/sprite_atlas_icon.png");
        case AssetType::Tilemap:
            return loadDefault(AssetType::Tilemap, "Icons/Assets/sprite_atlas_icon.png");
        case AssetType::Shader:
            return loadDefault(AssetType::Shader, "Icons/Assets/shader_icon.png");
        case AssetType::Scene:
            return loadDefault(AssetType::Scene, "Icons/Assets/scene_icon.png");
        default:
            return AssetRef<Texture2DAsset>();
        }
    }

    bool AssetDatabase::RebuildAndSaveManifestForRoot(int rootIndex)
    {
        const auto& roots =
            ServiceLocator::Get<AssetImporterRegistry>().GetAssetRoots();

        if (rootIndex < 0 ||
            rootIndex >= static_cast<int>(roots.size()))
        {
            return false;
        }

        AssetManifest manifest;

        AssetLibrary& assets = *m_pAssetLib;

        for (const auto& [handle, path] : m_HandleToPath)
        {
            if (path.Root != rootIndex)
                continue;

            const AssetMeta* meta =
                assets.GetMeta(handle);

            if (!meta || !meta->IsValid())
                continue;

            manifest.Add(*meta);
        }

        const auto& path = roots[rootIndex].manifestPath;
        const auto temp = path.string() + "." + std::to_string(UUID()) + ".tmp";
        if (!manifest.SaveToFile(temp)) return false;
        std::error_code ec;
        fs::rename(temp, path, ec);
        if (!ec) return true;
        fs::remove(temp, ec);
        return false;
    }
}
