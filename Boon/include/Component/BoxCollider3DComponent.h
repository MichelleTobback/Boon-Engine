#pragma once
#include "Core/Boon.h"
#include <glm/glm.hpp>

namespace Boon
{
    BCLASS(Name = "Box collider 3D")
    struct BoxCollider3DComponent
    {
        BPROPERTY()
        glm::vec3 Size{ 1.f };
        BPROPERTY()
        bool Enabled = true;
        BPROPERTY()
        bool IsTrigger = false;
        BPROPERTY()
        glm::vec3 Offset{ 0.f };
        BPROPERTY()
        int Layer = 1;
        BPROPERTY()
        int Mask = 65535;
        BPROPERTY()
        float Friction = .5f;
        BPROPERTY()
        float Restitution = 0.f;
    };
}
