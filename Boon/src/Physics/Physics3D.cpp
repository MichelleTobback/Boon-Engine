#include "Physics/Physics3D.h"
#include "Scene/Scene.h"

namespace Boon::Physics3D
{
    glm::vec3 Move(Scene& scene, glm::vec3 center, glm::vec3 half, glm::vec3 delta, QueryFilter filter)
    {
        return scene.GetPhysics3D().Move(center, half, delta, filter);
    }

    Hit Raycast(Scene& scene, glm::vec3 origin, glm::vec3 direction, float distance, QueryFilter filter)
    {
        return scene.GetPhysics3D().Raycast(origin, direction, distance, filter);
    }
}
