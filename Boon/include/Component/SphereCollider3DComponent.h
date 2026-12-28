#pragma once
#include "Core/Boon.h"
#include <glm/glm.hpp>
namespace Boon
{
    BCLASS(Name = "Sphere collider 3D")
    struct SphereCollider3DComponent
    {
        BPROPERTY()
        float Radius = .5f;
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
