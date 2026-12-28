#pragma once
#include "Core/Boon.h"
#include <glm/glm.hpp>

namespace Boon
{
    BCLASS(Name = "Audio reverb zone 3D")
    struct AudioReverbZone3D final
    {
        BPROPERTY()
        glm::vec3 Size{10, 5, 10};
        BPROPERTY()
        float Send = .35f;
        BPROPERTY()
        float DecaySeconds = 1.2f;
        BPROPERTY()
        float Feather = .5f;

        float Weight(const glm::vec3& localPosition) const;
    };
}
