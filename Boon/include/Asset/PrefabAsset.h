#pragma once
#include "Asset/AssetSerializer.h"
#include "Scene/Prefab.h"

namespace Boon
{
    class PrefabAsset final : public Asset
    {
    public:
        using Type = Prefab;
        explicit PrefabAsset(AssetHandle handle) : Asset(handle) {}
        std::shared_ptr<Prefab> GetInstance() const { return m_Prefab; }
        const std::vector<AssetHandle>& GetDependencies() const { return m_Dependencies; }

    private:
        std::shared_ptr<Prefab> m_Prefab;
        std::vector<AssetHandle> m_Dependencies;
        friend struct AssetSerializer<PrefabAsset>;
    };

    template<> struct AssetTraits<PrefabAsset>
    {
        static constexpr AssetType Type = AssetType::Prefab;
        static constexpr const char* Name = "Prefab";
    };

    template<> struct AssetSerializer<PrefabAsset>
    {
        static PrefabAsset* Load(Buffer& buffer, const AssetMeta& meta);
        static Buffer Serialize(PrefabAsset* asset);
    };
}
