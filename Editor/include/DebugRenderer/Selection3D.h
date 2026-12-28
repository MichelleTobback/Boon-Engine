#pragma once

#include <Scene/GameObject.h>
#include <Physics/ColliderGeometry3D.h>
#include <Component/CameraComponent.h>
#include <Component/Light3DComponent.h>
#include <imgui.h>
#include <glm/gtc/constants.hpp>
#include <cmath>

namespace BoonEditor
{
    // Draw only to the clipped ImGui overlay. Leave scene colors and picking IDs intact.
    inline void DrawSelection3D(Boon::GameObject object, const glm::mat4& vp,
        glm::vec2 imageOrigin, glm::vec2 viewportSize, ImDrawList* draw)
    {
        auto& transform = object.GetTransform();
        const glm::vec3 origin = transform.GetWorldPosition();
        const auto project = [&](glm::vec4 p) {
            return ImVec2(imageOrigin.x + viewportSize.x * (.5f + .5f * p.x / p.w),
                          imageOrigin.y + viewportSize.y * (.5f - .5f * p.y / p.w));
        };
        const auto line = [&](glm::vec3 from, glm::vec3 to, ImU32 color) {
            glm::vec4 a = vp * glm::vec4(from, 1), b = vp * glm::vec4(to, 1);
            // Clip in homogeneous coordinates before dividing by w.
            for (int i = 0; i < 3; ++i)
            {
                for (float sign : {-1.f, 1.f})
                {
                    float d0 = a.w + sign * a[i], d1 = b.w + sign * b[i];
                    if (!std::isfinite(d0) || !std::isfinite(d1) || (d0 < 0 && d1 < 0)) return;
                    if (d0 < 0) a = glm::mix(a, b, d0 / (d0 - d1));
                    else if (d1 < 0) b = glm::mix(a, b, d0 / (d0 - d1));
                }
            }
            if (a.w > 0 && b.w > 0) draw->AddLine(project(a), project(b), color, 1.5f);
        };
        const auto box = [&](auto corner, ImU32 color) {
            glm::vec3 corners[8];
            for (int i = 0; i < 8; ++i)
                corners[i] = corner(glm::vec3((i & 1) ? 1 : -1, (i & 2) ? 1 : -1, (i & 4) ? 1 : -1));
            for (int i = 0; i < 8; ++i)
                for (int bit : {1, 2, 4})
                    if (!(i & bit)) line(corners[i], corners[i | bit], color);
        };
        Boon::Physics3D::ColliderGeometry collider;
        if (Boon::Physics3D::GetColliderGeometry(object, collider))
        {
            const auto color = collider.IsTrigger ? IM_COL32(255,160,50,220) : IM_COL32(70,235,150,210);
            auto world = [&](glm::vec3 p) { return collider.Center + collider.Rotation * p; };
            if (collider.Shape == Boon::Physics3D::ColliderGeometry::Kind::Box)
                box([&](glm::vec3 p) { return world(p * collider.HalfExtents); }, color);
            else
            {
                const float h = collider.HalfCylinder;
                const glm::vec3 x(collider.Radius,0,0), y(0,collider.Radius,0), z(0,0,collider.Radius);
                for (float sign : {-1.f, 1.f})
                {
                    const glm::vec3 cap(0,sign*h,0);
                    auto arc = [&](glm::vec3 a, glm::vec3 b, int segments)
                    {
                        auto prev = world(cap + a);
                        for (int i = 1; i <= segments; ++i)
                        {
                            const float angle = i * glm::pi<float>() / 16.f;
                            auto next = world(cap + a * std::cos(angle) + b * std::sin(angle));
                            line(prev, next, color);
                            prev = next;
                        }
                    };
                    if (h > 0 || sign > 0) arc(x, z, 32);
                    arc(x, y * sign, 16);
                    arc(z, y * sign, 16);
                    if (h > 0)
                    {
                        line(world(cap + sign*x), world(-cap + sign*x), color);
                        line(world(cap + sign*z), world(-cap + sign*z), color);
                    }
                }
            }
        }
        if (object.HasComponent<Boon::CameraComponent>())
        {
            auto& camera = object.GetComponent<Boon::CameraComponent>().Camera;
            const auto inverse = transform.GetWorld() * glm::inverse(camera.GetProjection());
            box([&](glm::vec3 p) {
                auto world = inverse * glm::vec4(p,1);
                return glm::vec3(world) / world.w;
            }, IM_COL32(80,190,255,190));
        }
        if (!object.HasComponent<Boon::Light3DComponent>()) return;
        auto& light = object.GetComponent<Boon::Light3DComponent>();
        const float range = glm::max(.01f, light.Range);
        const auto forward = transform.GetForward(), up = transform.GetUp(), right = transform.GetRight();
        const ImU32 yellow = IM_COL32(255,215,80,200);
        const auto circle = [&](glm::vec3 center, glm::vec3 x, glm::vec3 y, bool cone) {
            auto prev = center + x;
            for (int i = 1; i <= 32; ++i)
            {
                float a = i * glm::two_pi<float>() / 32.f;
                const auto point = center + x * std::cos(a) + y * std::sin(a);
                line(prev, point, yellow);
                if (cone && i % 8 == 0) line(origin, point, yellow);
                prev = point;
            }
        };
        if (light.Type == 1)
        {
            circle(origin, right * range, up * range, false);
            circle(origin, right * range, forward * range, false);
            circle(origin, up * range, forward * range, false);
        }
        else if (light.Type == 2)
        {
            const float angle = glm::radians(glm::clamp(light.ConeAngle, 1.f, 89.f));
            const float radius = range * std::sin(angle);
            circle(origin + forward * (range * std::cos(angle)), right * radius, up * radius, true);
        }
        else
        {
            line(origin, origin + forward * 2.f, yellow);
            for (float sign : {-1.f,1.f})
                line(origin + forward * 2.f, origin + forward * 1.6f + right * (.2f * sign), yellow);
        }
    }
}
