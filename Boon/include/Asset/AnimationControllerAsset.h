#pragma once
#include "Asset/AssetSerializer.h"
#include <string_view>

namespace Boon
{
    class AnimationControllerAsset final : public Asset
    {
    public:
        struct Edge
        {
            std::string Trigger;
            int Target;
            float Duration;
        };
        struct State
        {
            std::string Name, Clip;
            float Speed;
            bool Loop;
            std::vector<Edge> Edges;
        };

        explicit AnimationControllerAsset(AssetHandle handle) : Asset(handle) {}
        const AnimationControllerAsset* GetInstance() const { return this; }
        std::vector<State> States;
        int Find(std::string_view name) const;
        const Edge* Transition(int from, std::string_view trigger) const;
    };

    template<> struct AssetTraits<AnimationControllerAsset>
    {
        static constexpr AssetType Type = AssetType::AnimationController;
        static constexpr const char* Name = "Animation controller";
    };

    template<> struct AssetSerializer<AnimationControllerAsset>
    {
        static AnimationControllerAsset* Load(Buffer& buffer, const AssetMeta& meta);
        static Buffer Serialize(AnimationControllerAsset* asset);
    };
}
