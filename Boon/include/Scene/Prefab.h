#pragma once
#include "Scene/GameObject.h"
#include "Asset/Asset.h"
#include <nlohmann/json_fwd.hpp>
#include <unordered_map>

namespace Boon
{
    // Prefabs are portable subtrees encoded with SceneSerializer. A link on
    // the root maps template UUIDs to persistent, instance-local scene UUIDs.
    class Prefab final
    {
    public:
        explicit Prefab(std::string document) : Document(std::move(document)) {}
        const std::string Document;
        static std::string Capture(GameObject root);
        static AssetHandle Source(GameObject root);
        static size_t Overrides(GameObject root);
        static bool Link(GameObject root, AssetHandle asset);
        static GameObject Instantiate(Scene& scene, AssetHandle asset, GameObject parent = {});
        static bool Refresh(Scene& scene);
        static bool Revert(GameObject root);
        static void Unpack(GameObject root);
        static void UpdateDocument(nlohmann::json& scene);
        static std::string RemapLink(const std::string& link,
            const std::unordered_map<uint64_t, uint64_t>& uuids);
    };
}
