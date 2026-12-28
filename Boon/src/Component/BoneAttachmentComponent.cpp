#include "Component/BoneAttachmentComponent.h"
#include "Component/MeshRendererComponent.h"
#include "Component/SkeletalAnimatorComponent.h"
#include "Scene/GameObject.h"
#include <algorithm>
#include <unordered_map>

namespace Boon
{
    void BoneAttachmentComponent::UpdateAll(Scene& scene)
    {
        auto attachments = scene.GetRegistry().view<BoneAttachmentComponent>();
        if (attachments.empty()) return;
        std::unordered_map<GameObjectID, std::vector<glm::mat4>> poses;
        std::vector<glm::mat4> palette;
        for (auto id : attachments)
        {
            GameObject child(id, &scene);
            auto parent = child.GetParent();
            if (!parent.IsValid() || !parent.HasComponent<MeshRendererComponent>()) continue;
            auto* mesh = parent.GetComponent<MeshRendererComponent>().Mesh.Get();
            if (!mesh || !mesh->IsSkinned()) continue;
            auto& attachment = attachments.get<BoneAttachmentComponent>(id);
            const auto& rig = mesh->GetSkeleton();
            auto node = std::find_if(rig.Nodes.begin(), rig.Nodes.end(),
                [&](const auto& entry) { return entry.Name == attachment.Node; });
            if (node == rig.Nodes.end()) continue;
            auto& pose = poses[static_cast<GameObjectID>(parent)];
            if (pose.empty())
            {
                if (auto* animator = scene.GetRegistry().try_get<SkeletalAnimatorComponent>(parent))
                    animator->SamplePose(rig, palette, &pose);
                else rig.Evaluate({-1, 0, false}, {-1, 0, false}, 1, -1, palette, &pose);
            }
            const auto& matrix = pose[size_t(node - rig.Nodes.begin())];
            glm::mat3 basis(matrix);
            if (std::abs(glm::determinant(basis)) < 1e-8f) continue;
            for (int i = 0; i < 3; ++i) basis[i] = glm::normalize(basis[i]);
            const auto rotation = glm::normalize(glm::quat_cast(basis)) * glm::quat(glm::radians(attachment.Rotation));
            auto& transform = child.GetTransform();
            transform.SetLocalTransform(glm::vec3(matrix * glm::vec4(attachment.Offset, 1)),
                rotation, transform.GetLocalScale());
        }
    }
}
