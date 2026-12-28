#pragma once

#include "Core/Memory/Buffer.h"
#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

namespace Boon
{
    // One mesh-local rig. Nodes are in parent-first order. Times are seconds.
    struct SkeletalAnimation
    {
        static constexpr uint32_t MaxBones = 128;
        struct KeyV { float Time; glm::vec3 Value; };
        struct KeyQ { float Time; glm::quat Value; };
        struct Channel
        {
            uint32_t NodeIndex;
            std::vector<KeyV> Positions, Scales;
            std::vector<KeyQ> Rotations;
        };
        struct Node
        {
            std::string Name;
            int Parent = -1;
            glm::vec3 Position{};
            glm::quat Rotation{1,0,0,0};
            glm::vec3 Scale{1.f};
        };
        struct Bone { uint32_t NodeIndex; glm::mat4 Offset{1.f}; };
        struct Clip
        {
            std::string Name;
            float Duration = 0;
            std::vector<Channel> Channels;
        };

        std::vector<glm::vec4> Joints, Weights;
        std::vector<Bone> Bones;
        std::vector<Node> Nodes;
        std::vector<Clip> Clips;

        void Sample(int clip, float seconds, bool loop, std::vector<glm::mat4>& palette) const;
        struct Playback { int Clip; float Time; bool Loop; };
        void Evaluate(Playback current, Playback previous, float weight, int stripTranslation,
            std::vector<glm::mat4>& palette, std::vector<glm::mat4>* nodes = nullptr) const;
        glm::vec3 RootTravel(Playback start, float delta, int node) const;
        bool Read(Buffer& buffer, size_t& cursor, size_t vertexCount);
        void Write(Buffer& buffer) const;
    };
}
