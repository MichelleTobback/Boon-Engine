#include "Asset/SkeletalAnimation.h"
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>
#include <algorithm>
#include <cmath>
#include <optional>

namespace Boon
{
    namespace
    {
        constexpr uint32_t SkinV1 = 0x314E4B53;

        template<class Key, class T>
        T Interpolate(const std::vector<Key>& keys, float t, T fallback)
        {
            if (keys.empty()) return fallback;
            auto next = std::upper_bound(keys.begin(), keys.end(), t,
                [](float time, const Key& key) { return time < key.Time; });
            if (next == keys.begin()) return next->Value;
            if (next == keys.end()) return keys.back().Value;
            const auto& prev = *std::prev(next);
            const float f = (t - prev.Time) / (next->Time - prev.Time);
            if constexpr (std::is_same_v<T, glm::quat>)
                return glm::normalize(glm::slerp(prev.Value, next->Value, f));
            else
                return glm::mix(prev.Value, next->Value, f);
        }

        template<class T>
        bool Finite(const T& value)
        {
            auto ptr = glm::value_ptr(value);
            return std::all_of(ptr, ptr + sizeof(T)/sizeof(float), [](float f) { return std::isfinite(f); });
        }
    }

    namespace
    {
        struct TrackSet
        {
            std::vector<const SkeletalAnimation::Channel*> Tracks;
            float Time = 0;

            TrackSet(const SkeletalAnimation& rig, SkeletalAnimation::Playback playback)
                : Tracks(rig.Nodes.size())
            {
                if (playback.Clip < 0 || playback.Clip >= int(rig.Clips.size())) return;
                const auto& clip = rig.Clips[playback.Clip];
                if (clip.Duration > 0 && std::isfinite(playback.Time))
                {
                    Time = playback.Loop ? std::fmod(playback.Time, clip.Duration)
                                         : std::clamp(playback.Time, 0.f, clip.Duration);
                    if (Time < 0) Time += clip.Duration;
                }
                for (const auto& ch : clip.Channels) Tracks[ch.NodeIndex] = &ch;
            }
        };
    }

    void SkeletalAnimation::Sample(int index, float seconds, bool loop, std::vector<glm::mat4>& palette) const
    {
        Evaluate({index, seconds, loop}, {-1, 0, false}, 1, -1, palette);
    }

    void SkeletalAnimation::Evaluate(Playback current, Playback previous, float weight, int stripTranslation,
        std::vector<glm::mat4>& palette, std::vector<glm::mat4>* nodes) const
    {
        TrackSet target(*this, current);
        std::optional<TrackSet> source;
        if (previous.Clip >= 0 && weight < 1.f) source.emplace(*this, previous);
        weight = std::clamp(weight, 0.f, 1.f);
        std::vector<glm::mat4> scratch;
        auto& world = nodes ? *nodes : scratch;
        world.resize(Nodes.size());
        for (size_t i = 0; i < Nodes.size(); ++i)
        {
            const auto& node = Nodes[i];
            auto p = node.Position;
            auto q = node.Rotation;
            auto s = node.Scale;
            if (const auto* ch = target.Tracks[i])
            {
                p = Interpolate(ch->Positions, target.Time, p);
                q = Interpolate(ch->Rotations, target.Time, q);
                s = Interpolate(ch->Scales, target.Time, s);
            }
            if (source)
            {
                const auto* ch = source->Tracks[i];
                auto oldP = ch ? Interpolate(ch->Positions, source->Time, node.Position) : node.Position;
                auto oldQ = ch ? Interpolate(ch->Rotations, source->Time, node.Rotation) : node.Rotation;
                auto oldS = ch ? Interpolate(ch->Scales, source->Time, node.Scale) : node.Scale;
                p = glm::mix(oldP, p, weight);
                q = glm::normalize(glm::slerp(oldQ, q, weight));
                s = glm::mix(oldS, s, weight);
            }
            if (int(i) == stripTranslation) p = node.Position;
            const auto local = glm::scale(glm::translate(glm::mat4(1), p) * glm::mat4_cast(q), s);
            world[i] = node.Parent < 0 ? local : world[node.Parent] * local;
        }
        palette.resize(Bones.size());
        for (size_t i = 0; i < Bones.size(); ++i)
            palette[i] = world[Bones[i].NodeIndex] * Bones[i].Offset;
    }

    glm::vec3 SkeletalAnimation::RootTravel(Playback start, float delta, int node) const
    {
        if (start.Clip < 0 || start.Clip >= int(Clips.size()) || node < 0 || node >= int(Nodes.size()) ||
            !std::isfinite(start.Time + delta)) return {};
        const auto& clip = Clips[start.Clip];
        if (clip.Duration <= 0) return {};
        for (const auto& channel : clip.Channels)
        {
            if (int(channel.NodeIndex) != node || channel.Positions.empty()) continue;
            const auto sample = [&](float t) { return Interpolate(channel.Positions, t, Nodes[node].Position); };
            const auto travel = sample(clip.Duration) - sample(0);
            auto position = [&](float t)
            {
                if (!start.Loop) return sample(std::clamp(t, 0.f, clip.Duration));
                const float cycles = std::floor(t / clip.Duration);
                return sample(t - cycles * clip.Duration) + cycles * travel;
            };
            return position(start.Time + delta) - position(start.Time);
        }
        return {};
    }

    void SkeletalAnimation::Write(Buffer& out) const
    {
        out.Write(SkinV1);
        auto count = [&](const auto& v) { out.Write(static_cast<uint32_t>(v.size())); };
        auto array = [&](const auto& v) { out.WriteRaw(v.data(), v.size() * sizeof(v[0])); };
        count(Nodes);
        for (const auto& n : Nodes)
        {
            out.WriteString(n.Name);
            out.Write(n.Parent);
            out.Write(n.Position);
            out.Write(n.Rotation);
            out.Write(n.Scale);
        }
        count(Bones);
        for (const auto& b : Bones) { out.Write(b.NodeIndex); out.Write(b.Offset); }
        array(Joints);
        array(Weights);
        count(Clips);
        for (const auto& clip : Clips)
        {
            out.WriteString(clip.Name);
            out.Write(clip.Duration);
            count(clip.Channels);
            for (const auto& ch : clip.Channels)
            {
                out.Write(ch.NodeIndex);
                count(ch.Positions); array(ch.Positions);
                count(ch.Scales); array(ch.Scales);
                count(ch.Rotations); array(ch.Rotations);
            }
        }
    }

    bool SkeletalAnimation::Read(Buffer& in, size_t& cursor, size_t vertices)
    {
        auto fits = [&](size_t bytes) { return cursor <= in.Size() && bytes <= in.Size() - cursor; };
        auto read = [&](auto& value) {
            if (!fits(sizeof(value))) return false;
            in.ReadRaw(&value, sizeof(value), cursor);
            return true;
        };
        auto name = [&](std::string& str) {
            uint32_t length;
            if (!read(length) || length > 4096 || !fits(length)) return false;
            str.resize(length);
            in.ReadRaw(str.data(), length, cursor);
            return true;
        };
        auto array = [&](auto& values, size_t count) {
            const size_t bytes = count * sizeof(values[0]);
            if (!fits(bytes)) return false;
            values.resize(count);
            in.ReadRaw(values.data(), bytes, cursor);
            return true;
        };
        auto keys = [&](auto& values) {
            uint32_t count;
            if (!read(count) || count > 10000000 || !array(values, count)) return false;
            float previous = -std::numeric_limits<float>::max();
            for (const auto& key : values)
            {
                if (!std::isfinite(key.Time) || key.Time < previous || !Finite(key.Value)) return false;
                previous = key.Time;
            }
            return true;
        };
        uint32_t tag, count;
        if (!read(tag) || tag != SkinV1 || !read(count) || !count || count > 65536) return false;
        Nodes.resize(count);
        for (int i = 0; i < int(count); ++i)
        {
            auto& n = Nodes[i];
            if (!name(n.Name) || !read(n.Parent) || n.Parent < -1 || n.Parent >= i ||
                !read(n.Position) || !read(n.Rotation) || !read(n.Scale) ||
                !Finite(n.Position) || !Finite(n.Rotation) || !Finite(n.Scale) ||
                std::abs(glm::length(n.Rotation) - 1.f) > .001f) return false;
        }
        if (!read(count) || !count || count > MaxBones) return false;
        Bones.resize(count);
        for (auto& b : Bones)
            if (!read(b.NodeIndex) || b.NodeIndex >= Nodes.size() || !read(b.Offset) || !Finite(b.Offset)) return false;
        if (!array(Joints, vertices) || !array(Weights, vertices)) return false;
        for (size_t i = 0; i < vertices; ++i)
        {
            float sum = 0;
            for (int j = 0; j < 4; ++j)
            {
                float id = Joints[i][j], w = Weights[i][j];
                if (id < 0 || id >= Bones.size() || std::floor(id) != id || !std::isfinite(w) || w < 0) return false;
                sum += w;
            }
            if (std::abs(sum - 1) > .001f) return false;
        }
        if (!read(count) || count > 4096) return false;
        Clips.resize(count);
        for (auto& clip : Clips)
        {
            if (!name(clip.Name) || !read(clip.Duration) || !std::isfinite(clip.Duration) || clip.Duration < 0 ||
                !read(count) || count > Nodes.size() || !fits(size_t(count)*16)) return false;
            clip.Channels.resize(count);
            for (auto& ch : clip.Channels)
            {
                if (!read(ch.NodeIndex) || ch.NodeIndex >= Nodes.size() ||
                    !keys(ch.Positions) || !keys(ch.Scales) || !keys(ch.Rotations)) return false;
                for (const auto& key : ch.Rotations)
                    if (std::abs(glm::length(key.Value) - 1.f) > .001f) return false;
            }
        }
        return true;
    }
}
