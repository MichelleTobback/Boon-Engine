#pragma once
#include "Core/Boon.h"
#include <glm/glm.hpp>
#include <string>

namespace Boon
{
    class Scene;
    // The parent carries the skinned mesh. The child's scale stays authored.
    BCLASS(Name = "Bone attachment")
    struct BoneAttachmentComponent
    {
        BPROPERTY()
        std::string Node;
        BPROPERTY()
        glm::vec3 Offset{};
        BPROPERTY()
        glm::vec3 Rotation{};

        static void UpdateAll(Scene& scene);
    };
}
