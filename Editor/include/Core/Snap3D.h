#pragma once
#include "Core/TransformGroup.h"
#include <Component/MeshRendererComponent.h>
#include <glm/gtc/type_ptr.hpp>
#include <limits>

namespace BoonEditor::Snap3D
{
    enum class Mode { Surface, Vertex };
    struct Hit
    {
        float Distance = std::numeric_limits<float>::max();
        glm::vec3 Position{};
        explicit operator bool() const { return Distance < std::numeric_limits<float>::max(); }
    };

    inline Hit Raycast(glm::vec3 origin, glm::vec3 ray, const std::vector<float>& positions,
                       const std::vector<uint32_t>& indices, const glm::mat4& world, Mode mode)
    {
        Hit best;
        if (glm::length(ray) < 1e-6f || std::abs(glm::determinant(world)) < 1e-8f) return best;
        const auto inverse = glm::inverse(world);
        origin = glm::vec3(inverse * glm::vec4(origin, 1));
        ray = glm::mat3(inverse) * glm::normalize(ray);
        for (size_t i = 0; i + 2 < indices.size(); i += 3)
        {
            const size_t a = indices[i], b = indices[i+1], c = indices[i+2];
            if (std::max({a,b,c}) >= positions.size()/3) continue;
            const auto v = glm::make_vec3(positions.data() + a*3);
            const auto ab = glm::make_vec3(positions.data() + b*3) - v;
            const auto ac = glm::make_vec3(positions.data() + c*3) - v;
            const auto cross = glm::cross(ray, ac);
            const float det = glm::dot(ab, cross);
            if (std::abs(det) < 1e-8f) continue;
            const auto from = origin - v;
            const float u = glm::dot(from, cross) / det;
            if (u < 0 || u > 1) continue;
            const auto q = glm::cross(from, ab);
            const float w = glm::dot(ray, q) / det;
            if (w < 0 || u + w > 1) continue;
            const float d = glm::dot(ac, q) / det;
            if (d <= 0 || d >= best.Distance) continue;
            auto point = glm::vec3(world * glm::vec4(origin + ray * d, 1));
            best = {d, point};
            if (mode == Mode::Vertex)
            {
                float nearest = std::numeric_limits<float>::max();
                for (auto corner : {v, v+ab, v+ac})
                {
                    auto p = glm::vec3(world * glm::vec4(corner, 1));
                    const float distance = glm::distance(point, p);
                    if (distance < nearest) { best.Position = p; nearest = distance; }
                }
            }
        }
        return best;
    }

    inline Hit Pick(Boon::Scene& scene, const TransformGroup& group, glm::vec3 eye, glm::vec3 ray, Mode mode)
    {
        static const std::vector<float> cube{
            -.5f,-.5f,-.5f, .5f,-.5f,-.5f, .5f,.5f,-.5f, -.5f,.5f,-.5f,
            -.5f,-.5f,.5f, .5f,-.5f,.5f, .5f,.5f,.5f, -.5f,.5f,.5f};
        static const std::vector<uint32_t> faces{
            0,1,2,0,2,3,4,5,6,4,6,7,0,1,5,0,5,4,3,2,6,3,6,7,0,4,7,0,7,3,1,2,6,1,6,5};
        Hit best;
        for (auto entity : scene.GetAllGameObjectsWith<Boon::MeshRendererComponent>())
        {
            Boon::GameObject object(entity, &scene);
            auto& mesh = object.GetComponent<Boon::MeshRendererComponent>();
            if (!mesh.Visible || SceneEditing::Hidden(object) || SceneEditing::Locked(object)) continue;
            bool selected = false;
            for (auto p = object; p.IsValid(); p = p.GetParent())
                if (std::any_of(group.Members.begin(), group.Members.end(),
                    [&](auto& m) { return m.Id == p.GetUUID(); })) { selected = true; break; }
            if (selected) continue;
            auto* asset = mesh.Mesh.Get();
            const auto hit = Raycast(eye, ray, asset ? asset->GetPositions() : cube,
                asset ? asset->GetIndices() : faces, object.GetTransform().GetWorld(), mode);
            if (hit.Distance < best.Distance) best = hit;
        }
        return best;
    }
}
