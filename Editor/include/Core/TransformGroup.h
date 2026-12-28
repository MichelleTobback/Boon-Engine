#pragma once
#include "Core/SceneEditing.h"
#include <algorithm>
#include <glm/gtc/matrix_transform.hpp>

namespace BoonEditor
{
    // Always compute from the mouse-down pose. A selected descendant inherits
    // its parent's edit once, regardless of hierarchy selection order.
    struct TransformGroup
    {
        struct Member
        {
            Boon::UUID Id;
            glm::vec3 Position, Scale, World;
            glm::quat Rotation, ParentRotation;
            glm::mat4 InverseParent;
        };
        std::vector<Member> Members;
        glm::vec3 Pivot{};
        glm::quat Basis{1,0,0,0};

        static TransformGroup Capture(const std::vector<Boon::GameObject>& selection, bool local)
        {
            TransformGroup result;
            if (selection.empty()) return result;
            auto primary = selection.front();
            if (local) result.Basis = primary.GetTransform().GetWorldRotation();
            for (auto object : selection)
            {
                if (SceneEditing::Locked(object) || SceneEditing::Hidden(object)) continue;
                bool inherited = false;
                for (auto p = object.GetParent(); p.IsValid(); p = p.GetParent())
                    if (std::find(selection.begin(), selection.end(), p) != selection.end()) { inherited = true; break; }
                if (inherited) continue;
                auto& t = object.GetTransform();
                auto parent = object.GetParent();
                const auto world = parent.IsValid() ? parent.GetTransform().GetWorld() : glm::mat4(1);
                if (std::abs(glm::determinant(world)) < 1e-8f) return {};
                const auto rotation = parent.IsValid() ? parent.GetTransform().GetWorldRotation() : glm::quat(1,0,0,0);
                result.Members.push_back({object.GetUUID(), t.GetLocalPosition(), t.GetLocalScale(),
                    t.GetWorldPosition(), t.GetLocalRotation(), rotation, glm::inverse(world)});
                result.Pivot += t.GetWorldPosition();
            }
            if (!result.Members.empty()) result.Pivot /= float(result.Members.size());
            return result;
        }

        void Apply(Boon::Scene& scene) const
        {
            for (auto& m : Members)
                if (auto obj = scene.GetGameObject(m.Id); obj.IsValid())
                    obj.GetTransform().SetLocalTransform(m.Position, m.Rotation, m.Scale);
        }

        TransformGroup Moved(glm::vec3 offset, glm::quat turn, glm::vec3 scale) const
        {
            auto result = *this;
            for (auto& m : result.Members)
            {
                const auto p = glm::inverse(Basis) * (m.World - Pivot);
                const auto target = Pivot + offset + turn * (Basis * (scale * p));
                m.Position = glm::vec3(m.InverseParent * glm::vec4(target, 1));
                const auto orientation = m.ParentRotation * m.Rotation;
                m.Rotation = glm::normalize(glm::inverse(m.ParentRotation) * turn * orientation);
                // A TRS cannot store shear. Project the scaled local axes back
                // onto their original directions when object bases differ.
                const auto relative = glm::mat3_cast(glm::inverse(Basis) * orientation);
                for (int i = 0; i < 3; ++i)
                    m.Scale[i] *= glm::dot(relative[i], scale * relative[i]);
            }
            return result;
        }
    };
}
