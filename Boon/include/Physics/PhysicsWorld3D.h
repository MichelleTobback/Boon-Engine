#pragma once
#include "Physics3D.h"
#include <memory>

namespace Boon
{
    class PhysicsWorld3D
    {
    public:
        ~PhysicsWorld3D();
        Physics3D::Hit Raycast(glm::vec3 origin, glm::vec3 direction, float distance, Physics3D::QueryFilter filter = {});
        glm::vec3 Move(glm::vec3 center, glm::vec3 half, glm::vec3 delta, Physics3D::QueryFilter filter = {});

    private:
        friend class Scene;
        explicit PhysicsWorld3D(Scene& owner);
        void Begin();
        void End();
        void Step();
        void Remove(GameObjectID id);

        struct Impl;
        std::unique_ptr<Impl> m_Impl;
    };
}
