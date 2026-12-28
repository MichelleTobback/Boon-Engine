#pragma once
#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

namespace Boon
{
    class GameObject;

    namespace Physics3D
    {
        struct ColliderGeometry
        {
            enum class Kind { Box, Sphere, Capsule, Character };
            Kind Shape = Kind::Box;
            glm::vec3 Center{}, HalfExtents{};
            glm::quat Rotation{1, 0, 0, 0};
            float Radius = 0, HalfCylinder = 0;
            bool IsTrigger = false;
        };

        // Authoring geometry in world space. Does not initialize a physics world.
        bool GetColliderGeometry(GameObject object, ColliderGeometry& out);
    }
}
