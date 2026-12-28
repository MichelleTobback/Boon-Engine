#include "Component/SceneComponent.h"
#pragma once

#include "Component/EnvironmentComponent.h"
#include "Component/Light3DComponent.h"
#include "Renderer/RenderContext.h"
#include "Scene/Scene.h"
#include <glm/gtc/matrix_transform.hpp>
#include <algorithm>
#include <array>
#include <cmath>

namespace Boon::ShadowViews
{
    // Approximate black-body chromaticity in display RGB, then convert the
    // tint to linear light before applying the authored color and intensity.
    inline glm::vec3 TemperatureColor(float kelvin)
    {
        if (kelvin <= 0.f) return glm::vec3(1);
        const float t = std::clamp(kelvin,1000.f,40000.f) / 100.f;
        const auto linear = [](float c) {
            c = std::clamp(c,0.f,1.f);
            return c <= .04045f ? c / 12.92f : std::pow((c + .055f)/1.055f,2.4f);
        };
        return {
            linear(t <= 66 ? 1.f : 1.292936f * std::pow(t-60.f,-.133204f)),
            linear(t <= 66 ? .390081f * std::log(t)-.631841f : 1.129891f * std::pow(t-60.f,-.075515f)),
            linear(t >= 66 ? 1.f : t <= 19 ? 0.f : .543206f * std::log(t-10.f)-1.196254f)
        };
    }

    // One atlas, with consecutive views per light. Matches the std140 Lighting block.
    struct Lighting
    {
        glm::mat4 LightVP{1.f};
        glm::vec4 Info{}; // lights, tiles, columns, rows
        glm::vec4 PositionType[16]{};
        glm::vec4 DirectionCone[16]{};
        glm::vec4 PowerRange[16]{};
        glm::vec4 Views[16]{}; // first tile, count, near plane, volumetric strength
        glm::mat4 Matrices[12]{};
        glm::vec4 Splits{}, Forward{}, ShadowParams{};
        glm::vec4 Physical[16]{};
    };

    inline glm::mat4 FitCascade(const RenderContext& context, float start, float end,
        const glm::vec3& direction, const glm::vec3& up, float tileSize, float casterRange)
    {
        const auto inverse = glm::inverse(context.ViewProjection);
        glm::vec3 center(0);
        std::array<glm::vec3,8> corners;
        int i = 0;
        for (float x : {-1.f,1.f}) for (float y : {-1.f,1.f})
        {
            const auto a = inverse * glm::vec4(x,y,-1,1);
            const auto b = inverse * glm::vec4(x,y,1,1);
            for (float d : {start,end})
            {
                const auto t = (d - context.Near) / (context.Far - context.Near);
                corners[i] = glm::mix(glm::vec3(a)/a.w, glm::vec3(b)/b.w, t);
                center += corners[i++] / 8.f;
            }
        }
        float radius = .1f;
        for (auto corner : corners) radius = std::max(radius, glm::distance(center, corner));
        radius = std::ceil(radius * 16.f) / 16.f;
        // Stabilize the light-space origin at whole shadow texels.
        auto basis = glm::lookAt(glm::vec3(0), direction, up);
        auto local = basis * glm::vec4(center, 1);
        const float texel = 2.f * radius / tileSize;
        local.x = std::round(local.x / texel) * texel;
        local.y = std::round(local.y / texel) * texel;
        center = glm::vec3(glm::transpose(basis) * local);
        const float depth = radius + casterRange;
        return glm::ortho(-radius, radius, -radius, radius, .01f, 2.f*depth)
            * glm::lookAt(center - direction*depth, center, up);
    }

    inline Lighting Gather(RenderContext& context, const EnvironmentComponent* env)
    {
        Lighting data;
        auto view = context.Scene.GetAllGameObjectsWith<TransformComponent, Light3DComponent>();
        int i = 0, tile = 0;
        bool sun = false;
        const float resolution = env ? float(std::clamp(env->ShadowResolution,128,1024)) : 1024.f;
        data.ShadowParams = {env ? std::max(0.f,env->ShadowBias) : 1.f,
            env ? float(std::clamp(env->ShadowFilter,0,2)) : 1.f, resolution, env ? env->Ambient : -1.f};
        data.Forward = glm::vec4(context.Forward,0);
        for (auto entity : view)
        {
            if (context.EditorVisibility && context.Scene.GetRegistry().get<SceneComponent>(entity)
                .HasFlagInHierarchy(SceneComponent::Hidden)) continue;
            auto [tr, light] = view.get<TransformComponent, Light3DComponent>(entity);
            if (light.Intensity <= 0 || light.Type < 0 || light.Type > 2) continue;
            const auto direction = tr.GetForward();
            const auto position = tr.GetWorldPosition();
            const float range = std::max(.1f,light.Range);
            const float cone = glm::radians(std::clamp(light.ConeAngle,1.f,89.f));
            data.PositionType[i] = {position, float(light.Type)};
            data.DirectionCone[i] = {direction, std::cos(cone)};
            data.PowerRange[i] = {light.Color * TemperatureColor(light.Temperature) * light.Intensity, range};
            data.Physical[i] = {std::max(.005f,light.SourceRadius), light.PhysicalFalloff ? 1.f : 0.f,
                light.Type == 0 && env ? std::clamp(env->CascadeBlend,0.f,.3f) : 0.f,
                light.Type == 0 && env ? glm::radians(std::clamp(env->SunAngularRadius,0.f,3.f)) : 0.f};
            const int count = light.Type == 1 ? 6 : light.Type == 0 && env ? std::clamp(env->Cascades,1,3) : 1;
            data.Views[i].w = std::clamp(light.VolumetricStrength,0.f,4.f);
            if (light.CastShadows && tile + count <= 12 && !(light.Type == 0 && sun))
            {
                data.Views[i] = {float(tile),float(count),.035f,data.Views[i].w};
                if (light.Type == 0)
                {
                    sun = true;
                    if (!env)
                    {
                        const float r = std::max(1.f,range);
                        data.Matrices[tile++] = glm::ortho(-r,r,-r,r,.01f,4*r)
                            * glm::lookAt(position - direction*(2*r), position, tr.GetUp());
                        data.Splits.x = 1.e20f;
                    }
                    else
                    {
                        const float nearZ = std::max(.01f,context.Near);
                        const float farZ = std::max(nearZ+.1f,std::min(context.Far,env->ShadowDistance));
                        float start = context.Near;
                        for (int j = 0; j < count; ++j)
                        {
                            const float t = float(j+1)/count;
                            const float end = glm::mix(glm::mix(nearZ,farZ,t), nearZ*std::pow(farZ/nearZ,t),.65f);
                            data.Splits[j] = end;
                            const float overlapStart = j > 0 ? std::max(context.Near, start * (1.f-data.Physical[i].z)) : start;
                            data.Matrices[tile++] = FitCascade(context,overlapStart,end,direction,tr.GetUp(),resolution,range);
                            start = end;
                        }
                    }
                }
                else if (light.Type == 2)
                    data.Matrices[tile++] = glm::perspective(2*cone,1.f,.035f,range)
                        * glm::lookAt(position, position+direction, tr.GetUp());
                else
                {
                    const glm::vec3 axes[] = {{1,0,0},{-1,0,0},{0,1,0},{0,-1,0},{0,0,1},{0,0,-1}};
                    for (auto axis : axes)
                    {
                        const glm::vec3 up = axis.y != 0 ? glm::vec3(0,0,axis.y) : glm::vec3(0,-1,0);
                        data.Matrices[tile++] = glm::perspective(glm::radians(90.f),1.f,.035f,range)
                            * glm::lookAt(position, position+axis, up);
                    }
                }
            }
            if (++i == 16) break;
        }
        const int columns = tile > 9 ? 4 : tile > 4 ? 3 : tile > 1 ? 2 : 1;
        data.Info = {float(i),float(tile),float(columns),float((tile + columns - 1)/columns)};
        return data;
    }
}
