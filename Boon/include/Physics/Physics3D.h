#pragma once
#include "Scene/GameObjectID.h"
#include <glm/glm.hpp>

namespace Boon
{
    class Scene;
    namespace Physics3D
    {
        struct Hit
        {
            GameObjectID Entity = NullGameObject;
            float Distance = 0.f;
            glm::vec3 Position{}, Normal{};
        };

        struct QueryFilter
        {
            int Mask = 65535;
            GameObjectID Ignore = NullGameObject;
            bool IncludeTriggers = false;
        };

        // The moving box starts outside solids. Sweep each axis to allow wall sliding.
        glm::vec3 Move(Scene& scene, glm::vec3 center, glm::vec3 halfExtents, glm::vec3 delta,
                       QueryFilter filter = {});
        Hit Raycast(Scene& scene, glm::vec3 origin, glm::vec3 direction, float distance,
                    QueryFilter filter = {});
    }
}
