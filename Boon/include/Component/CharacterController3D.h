#pragma once
#include "Core/Boon.h"
#include <glm/glm.hpp>
namespace Boon
{
    BCLASS(Name = "Character controller 3D")
    struct CharacterController3D final
    {
        BPROPERTY()
        float Radius = .32f;
        BPROPERTY()
        float Height = 1.84f;
        BPROPERTY()
        float StepHeight = .32f;
        BPROPERTY()
        float MaxSlope = 45.f;
        BPROPERTY()
        float GravityScale = 1.f;
        BPROPERTY()
        float JumpSpeed = 5.f;
        BPROPERTY()
        int Layer = 2;
        BPROPERTY()
        int Mask = 65535;
        BPROPERTY()
        bool Enabled = true;
        glm::vec3 DesiredVelocity{}, Velocity{};
        bool Grounded = false, JumpRequested = false;
        void Move(glm::vec3 velocity) { DesiredVelocity = velocity; }
        void Jump() { JumpRequested = true; }
    };
}
