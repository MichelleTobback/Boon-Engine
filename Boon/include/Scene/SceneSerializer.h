#pragma once
#include "Scene.h"
#include <filesystem>
#include <nlohmann/json_fwd.hpp>
#include <vector>

namespace Boon
{
	class SceneSerializer final
	{
	public:
		/**
		 * @brief Construct a serializer for the provided scene.
		 * @param scene Scene instance to serialize/deserialize.
		 */
		SceneSerializer(Scene& scene);

		/**
		 * @brief Serialize the scene to the destination path.
		 * @param dst Destination file path to write the scene representation.
		 */
		void Serialize(const std::filesystem::path& dst);

		/**
		 * @brief Deserialize scene data from the provided source path.
		 * @param src Source file path to read scene data from.
		 */
		void Deserialize(const std::filesystem::path& src);

		/**
		 * @brief Clear serialized data / internal caches used by the serializer.
		 */
		void Clear();

		/**
		 * @brief Copy scene contents from another scene instance.
		 * @param from Scene to copy data from.
		 */
		void Copy(Scene& from);

        // In-memory scene documents share the exact same codecs as scene files.
        void FlushEdits() { if (!m_Context.IsRunning()) m_Context.EndUpdate(); }
        nlohmann::json Snapshot();
        bool Restore(nlohmann::json document, bool replace = true);
        static void Validate(const nlohmann::json& document);

        // Duplicate selected subtrees. References between copies follow the new
        // objects. References to objects outside the selection remain shared.
        std::vector<GameObject> Duplicate(const std::vector<GameObject>& selection);

	private:
		bool Load(nlohmann::json& document, const std::filesystem::path& path, bool replace);
        void CopyObjects(const std::vector<GameObject>& objects, bool preserveIds, std::vector<GameObject>& copies);
        Scene& m_Context;
	};
}