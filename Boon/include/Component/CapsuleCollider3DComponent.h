#pragma once
#include "Core/Boon.h"
#include <glm/glm.hpp>
namespace Boon
{
    BCLASS(Name = "Capsule collider 3D")
    struct CapsuleCollider3DComponent
    {
        BPROPERTY()
        float Radius = .35f;
        BPROPERTY()
        float Height = 1.8f;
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
