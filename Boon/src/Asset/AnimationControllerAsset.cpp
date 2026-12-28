#include "Asset/AnimationControllerAsset.h"
#include <nlohmann/json.hpp>
#include <cmath>

namespace Boon
{
    int AnimationControllerAsset::Find(std::string_view name) const
    {
        for (int i = 0; i < int(States.size()); ++i)
            if (States[i].Name == name) return i;
        return -1;
    }

    const AnimationControllerAsset::Edge* AnimationControllerAsset::Transition(int from, std::string_view trigger) const
    {
        if (from >= 0 && from < int(States.size()))
            for (const auto& edge : States[from].Edges)
                if (edge.Trigger == trigger) return &edge;
        return nullptr;
    }

    AnimationControllerAsset* AssetSerializer<AnimationControllerAsset>::Load(Buffer& buffer, const AssetMeta& meta)
    try
    {
        if (!buffer.Size() || buffer.Size() > 1024 * 1024) return nullptr;
        const auto json = nlohmann::json::parse(buffer.Data(), buffer.Data() + buffer.Size());
        const auto& states = json.at("states");
        if (!states.is_array() || states.empty() || states.size() > 256) return nullptr;
        auto graph = std::make_unique<AnimationControllerAsset>(meta.uuid);
        for (const auto& state : states)
        {
            auto name = state.at("name").get<std::string>();
            auto clip = state.at("clip").get<std::string>();
            float speed = state.value("speed", 1.f);
            if (name.empty() || clip.empty() || graph->Find(name) >= 0 || !std::isfinite(speed)) return nullptr;
            graph->States.push_back({name, clip, speed, state.value("loop", true), {}});
        }
        if (json.contains("transitions"))
        {
            const auto& edges = json.at("transitions");
            if (!edges.is_array() || edges.size() > 4096) return nullptr;
            for (const auto& edge : edges)
            {
                const int from = graph->Find(edge.at("from").get<std::string>());
                const int to = graph->Find(edge.at("to").get<std::string>());
                auto trigger = edge.at("trigger").get<std::string>();
                const float duration = edge.value("seconds", .15f);
                if (from < 0 || to < 0 || trigger.empty() || graph->Transition(from, trigger) ||
                    !std::isfinite(duration) || duration < 0 || duration > 60) return nullptr;
                graph->States[from].Edges.push_back({trigger, to, duration});
            }
        }
        return graph.release();
    }
    catch (const nlohmann::json::exception&) { return nullptr; }

    Buffer AssetSerializer<AnimationControllerAsset>::Serialize(AnimationControllerAsset* graph)
    {
        nlohmann::json states = nlohmann::json::array(), edges = nlohmann::json::array();
        for (const auto& state : graph->States)
        {
            states.push_back({{"name", state.Name}, {"clip", state.Clip}, {"speed", state.Speed}, {"loop", state.Loop}});
            for (const auto& edge : state.Edges)
                edges.push_back({{"from", state.Name}, {"to", graph->States.at(edge.Target).Name},
                    {"trigger", edge.Trigger}, {"seconds", edge.Duration}});
        }
        const auto text = nlohmann::json{{"states", states}, {"transitions", edges}}.dump();
        Buffer result;
        result.WriteRaw(text.data(), text.size());
        return result;
    }
}
