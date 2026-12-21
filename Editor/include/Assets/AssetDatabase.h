#pragma once

#include "Asset/AssetRef.h"
#include "Asset/TextureAsset.h"
#include "Core/ServiceLocator.h"
#include "Asset/AssetLibrary.h"
#include "Assets/Importer/AssetImporterRegistry.h"

#include <filesystem>
#include <functional>
#include <string>
#include <unordered_map>

using namespace Boon;
namespace fs = std::filesystem;

namespace BoonEditor
{
	class AssetDatabase final
	{
	public:
		static AssetDatabase& Get();
		void Init(AssetLibrary& assetLib);

		void RegisterAsset(const std::string& path, AssetHandle handle, int rootIndex);
		AssetHandle GetHandle(const std::string& path) const;
		const std::filesystem::path& GetPath(AssetHandle handle) const;

		template<typename TAsset>
		AssetRef<TAsset> Load(const std::string& path)
		{
			return m_pAssetLib->Load<TAsset>(path);
		}

		template<typename TAsset>
		bool Export(AssetHandle handle)
		{
			const std::filesystem::path& path = m_HandleToPath.at(handle).SourcePath();
			return ServiceLocator::Get<AssetImporterRegistry>().Export<TAsset>(path, handle);
		}

		void Remove(const fs::path& path);
		void Remove(AssetHandle asset);
		void RemoveRecursively(const fs::path& folder);

		AssetHandle Move(const fs::path& from, const fs::path& to);
		void MoveRecursively(const fs::path& from, const fs::path& to);

		//returns new handle
		AssetHandle Copy(const fs::path& from, const fs::path& to);
		AssetHandle Copy(AssetHandle asset, const fs::path& to);
		std::vector<AssetHandle> CopyRecursively(const std::filesystem::path& from, const std::filesystem::path& to);

		AssetHandle Rename(const std::filesystem::path& from, const std::string& newName);
		AssetHandle Rename(AssetHandle asset, const std::string& newName);
		void RenameFolder(const std::filesystem::path& from, const std::string& newName);

		bool Exists(AssetHandle handle) const;
		bool Exists(const std::string& path) const;

		void Clear();

		void ForEachEntry(const std::function<void(AssetHandle, const std::string&)>& fn);

		void MarkDirty() { m_Dirty = true; }
		bool IsDirty() const { return m_Dirty; }
		void ClearDirty() { m_Dirty = false; }

		AssetRef<Texture2DAsset> GetThumbnail(AssetHandle handle) const;

		inline AssetLibrary& GetLibrary() { return *m_pAssetLib; }
		inline const AssetLibrary& GetLibrary() const { return *m_pAssetLib; }

	private:
		AssetDatabase();

		struct DatabasePath
		{
			int Root;
			std::filesystem::path Path;

			DatabasePath() = default;
			DatabasePath(const DatabasePath& other)
				: Root(other.Root)
			{
			}

			DatabasePath(DatabasePath&& other) noexcept
				: Root(std::move(other.Root))
			{
			}

			DatabasePath& operator=(const DatabasePath& other)
			{
				if (this != &other)
					Root = other.Root;

				return *this;
			}

			DatabasePath& operator=(DatabasePath&& other) noexcept
			{
				if (this != &other)
					Root = std::move(other.Root);

				return *this;
			}

			std::filesystem::path FullPath() const 
			{
				if (Path.is_absolute())
					return Path;

				AssetLibrary& assetLib = ServiceLocator::Get<AssetLibrary>();
				const auto& roots = assetLib.GetRuntimeAssetRoots();
				if (Root >= roots.size())
					return Path;

				return roots[Root] / Path;
			}

			std::filesystem::path SourcePath() const
			{
				if (Path.is_absolute())
					return Path;

				AssetImporterRegistry& importer = ServiceLocator::Get<AssetImporterRegistry>();

				const auto& roots = importer.GetAssetRoots();
				if (Root >= roots.size())
					return Path;

				return roots[Root].sourceRoot / Path;
			}
		};

		void RebuildAndSaveManifestForRoot(int rootIndex);

		std::unordered_map<AssetHandle, DatabasePath> m_HandleToPath;
		std::unordered_map<std::string, AssetHandle> m_PathToHandle;
		bool m_Dirty = false;
		AssetLibrary* m_pAssetLib = nullptr;

		mutable std::unordered_map<AssetType, AssetRef<Texture2DAsset>> m_DefaultTextures;
	};
}