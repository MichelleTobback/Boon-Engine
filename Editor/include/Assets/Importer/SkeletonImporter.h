#pragma once

#include <Asset/SkeletalAnimation.h>
#include <assimp/scene.h>
#include <unordered_map>
#include <cmath>

namespace Boon
{
    inline bool ImportSkeleton(const aiScene& scene,
        const std::vector<std::pair<unsigned, const aiNode*>>& instances, SkeletalAnimation& rig)
    {
        std::unordered_map<std::string, unsigned> byName;
        std::unordered_map<const aiNode*, unsigned> byNode;
        auto vec = [](const aiVector3D& v) { return glm::vec3(v.x,v.y,v.z); };
        auto quat = [](const aiQuaternion& q) { return glm::normalize(glm::quat(q.w,q.x,q.y,q.z)); };
        auto visit = [&](auto& self, const aiNode* node, int parent) -> bool {
            if (rig.Nodes.size() >= 65536) return false;
            const auto index = static_cast<unsigned>(rig.Nodes.size());
            byName.emplace(node->mName.C_Str(), index);
            byNode[node] = index;
            aiVector3D position, scale;
            aiQuaternion rotation;
            node->mTransformation.Decompose(scale, rotation, position);
            rig.Nodes.push_back({node->mName.C_Str(), parent, vec(position), quat(rotation), vec(scale)});
            for (unsigned i = 0; i < node->mNumChildren; ++i)
                if (!self(self, node->mChildren[i], index)) return false;
            return true;
        };
        if (!visit(visit, scene.mRootNode, -1)) return false;

        // A joint may be shared by submeshes with different inverse binds.
        auto paletteIndex = [&](unsigned node, const glm::mat4& offset) {
            for (unsigned i = 0; i < rig.Bones.size(); ++i)
                if (rig.Bones[i].NodeIndex == node && rig.Bones[i].Offset == offset) return i;
            rig.Bones.push_back({node, offset});
            return static_cast<unsigned>(rig.Bones.size() - 1);
        };
        for (const auto& [meshIndex, owner] : instances)
        {
            const aiMesh& mesh = *scene.mMeshes[meshIndex];
            const size_t base = rig.Joints.size();
            rig.Joints.resize(base + mesh.mNumVertices, glm::vec4(0));
            rig.Weights.resize(base + mesh.mNumVertices, glm::vec4(0));
            for (unsigned i = 0; i < mesh.mNumBones; ++i)
            {
                const auto& bone = *mesh.mBones[i];
                auto node = byName.find(bone.mName.C_Str());
                if (node == byName.end()) return false;
                glm::mat4 offset;
                for (int r = 0; r < 4; ++r)
                    for (int c = 0; c < 4; ++c) offset[c][r] = bone.mOffsetMatrix[r][c];
                unsigned id = paletteIndex(node->second, offset);
                if (id >= rig.MaxBones) return false;
                for (unsigned k = 0; k < bone.mNumWeights; ++k)
                {
                    const auto& influence = bone.mWeights[k];
                    if (influence.mVertexId >= mesh.mNumVertices || !std::isfinite(influence.mWeight)) return false;
                    auto& joints = rig.Joints[base + influence.mVertexId];
                    auto& weights = rig.Weights[base + influence.mVertexId];
                    int smallest = 0;
                    for (int j = 1; j < 4; ++j) if (weights[j] < weights[smallest]) smallest = j;
                    if (influence.mWeight <= weights[smallest]) continue;
                    joints[smallest] = float(id);
                    weights[smallest] = influence.mWeight;
                }
            }
            int rigid = -1;
            for (size_t i = base; i < rig.Joints.size(); ++i)
            {
                auto& w = rig.Weights[i];
                const float sum = w.x + w.y + w.z + w.w;
                if (sum > 0) w /= sum;
                else
                {
                    if (rigid < 0) rigid = int(paletteIndex(byNode.at(owner), glm::mat4(1)));
                    if (rigid >= int(rig.MaxBones)) return false;
                    rig.Joints[i].x = float(rigid);
                    w.x = 1;
                }
            }
        }
        if (scene.mNumAnimations > 4096) return false;
        for (unsigned i = 0; i < scene.mNumAnimations; ++i)
        {
            const auto& animation = *scene.mAnimations[i];
            const double rate = animation.mTicksPerSecond > 0 ? animation.mTicksPerSecond : 25.0;
            auto& clip = rig.Clips.emplace_back();
            clip.Name = animation.mName.length ? animation.mName.C_Str() : "Clip " + std::to_string(i);
            clip.Duration = float(animation.mDuration / rate);
            for (unsigned k = 0; k < animation.mNumChannels; ++k)
            {
                const auto& source = *animation.mChannels[k];
                auto node = byName.find(source.mNodeName.C_Str());
                if (node == byName.end()) continue;
                auto& channel = clip.Channels.emplace_back();
                channel.NodeIndex = node->second;
                auto keys = [&](auto* src, unsigned count, auto& dst, auto convert) {
                    dst.reserve(count);
                    for (unsigned j = 0; j < count; ++j)
                        dst.push_back({float(src[j].mTime / rate), convert(src[j].mValue)});
                };
                keys(source.mPositionKeys, source.mNumPositionKeys, channel.Positions, vec);
                keys(source.mRotationKeys, source.mNumRotationKeys, channel.Rotations, quat);
                keys(source.mScalingKeys, source.mNumScalingKeys, channel.Scales, vec);
            }
        }
        return !rig.Bones.empty();
    }
}
