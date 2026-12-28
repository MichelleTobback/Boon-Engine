#pragma once
#include "Core/Boon.h"
#include <glm/glm.hpp>
namespace Boon
{
    BCLASS(Name = "Rigidbody 3D")
    struct Rigidbody3D final
    {
        enum class BodyType { Static = 0, Dynamic = 1, Kinematic = 2 };
        BPROPERTY()
        int Type = (int)BodyType::Dynamic;
        BPROPERTY()
        float Mass = 1.f;
        BPROPERTY()
        float GravityScale = 1.f;
        BPROPERTY()
        float LinearDamping = .05f;
        BPROPERTY()
        float AngularDamping = .05f;
        BPROPERTY()
        bool FixedRotation = false;
        BPROPERTY()
        bool Continuous = false;
        glm::vec3 Velocity{}, AngularVelocity{}, PendingForce{}, PendingImpulse{}, PendingTorque{};
        glm::vec3 PendingSetVelocity{}, PendingSetAngularVelocity{};
        bool Awake = true, HasPendingSetVelocity = false, HasPendingSetAngularVelocity = false;
        void AddImpulse(const glm::vec3& v) { PendingImpulse += v; }
        void AddForce(const glm::vec3& v) { PendingForce += v; }
        void AddTorque(const glm::vec3& v) { PendingTorque += v; }
        void SetVelocity(const glm::vec3& v) { PendingSetVelocity = v; HasPendingSetVelocity = true; }
        glm::vec3 GetVelocity() const { return Velocity; }
        void SetAngularVelocity(const glm::vec3& v) { PendingSetAngularVelocity = v; HasPendingSetAngularVelocity = true; }
        glm::vec3 GetAngularVelocity() const { return AngularVelocity; }
    };
}
