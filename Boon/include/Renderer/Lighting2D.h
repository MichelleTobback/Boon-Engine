#pragma once
#include "Renderer/UniformBuffer.h"
#include <glm/glm.hpp>
#include <algorithm>
#include <span>
#include <cmath>

namespace Boon
{
    // All lengths and positions use the same planar coordinate system as the quad vertices.
    struct Light2D
    {
        glm::vec2 position{};
        float radius = 1, falloff = 2;
        glm::vec3 color{1};
        float energy = 1;
        glm::vec2 direction{}; // zero = point
        float outerCos = 0, innerCos = 1;
        int layers = -1;
        bool shadow = false;
    };

    struct Blocker2D
    {
        glm::vec2 a, b;
        int layers = -1;
    };

    class Lighting2D
    {
        // Matches Lighting2D.glsl. Larger scenes can cull and prioritize before uploading.
        struct alignas(16) Record { glm::vec4 pos, rgb, cone; glm::ivec4 flags; };
        struct alignas(16) Edge { glm::vec4 ends; glm::ivec4 mask; };
        struct alignas(16) View
        {
            glm::vec4 ambient;
            glm::ivec4 counts;
            Record lights[8];
            Edge edges[6];
        };
        static_assert(sizeof(View) == 736);
        std::shared_ptr<UniformBuffer> buffer = UniformBuffer::Create<View>(3);

    public:
        // Input order defines priority. One shadowed source per view.
        bool Upload(glm::vec3 ambient, std::span<const Light2D> lights,
                    std::span<const Blocker2D> edges = {})
        {
            View view{};
            view.ambient = {ambient, 1};
            view.counts = {0,0,-1,0};
            bool complete = true;
            for (const auto& light : lights)
            {
                if (light.radius <= 0 || light.energy <= 0 || !light.layers) continue;
                if (view.counts.x >= std::size(view.lights)) { complete = false; break; }
                int i = view.counts.x++;
                auto& slot = view.lights[i];
                auto dir = light.direction;
                if (glm::dot(dir, dir) > 0) dir = glm::normalize(dir);
                slot.pos = {light.position, light.radius, std::max(.01f,light.falloff)};
                slot.rgb = {light.color, light.energy};
                slot.cone = {dir, light.outerCos, std::max(light.outerCos + .0001f,light.innerCos)};
                slot.flags.x = light.layers;
                if (light.shadow && view.counts.z < 0) view.counts.z = i;
            }
            for (const auto& edge : edges)
            {
                if (view.counts.y >= std::size(view.edges)) { complete = false; break; }
                auto& slot = view.edges[view.counts.y++];
                slot.ends = {edge.a, edge.b};
                slot.mask.x = edge.layers;
            }
            buffer->SetValue(view);
            return complete;
        }
        void Bind() const { buffer->Bind(); }
    };
}
