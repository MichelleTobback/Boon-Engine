#pragma once
#include "Networking/NetIdentity.h"
#include "Component/TransformComponent.h"
#include "Scene/GameObject.h"
#include "Networking/Components/NetTransform3DPrediction.h"
#include "Networking/NetScene.h"
#include "Networking/NetDriver.h"
#include <glm/gtc/quaternion.hpp>

namespace Boon
{
    // NetRepCore tracks changes per property and periodically refreshes the
    // complete pose. Local TRS assumes identical parent topology on every peer.
    BCLASS(Name = "Network transform 3D")
    struct NetTransform3D
    {
        BPROPERTY(Replicated, HideInInspector)
        glm::vec3 Position{};
        BPROPERTY(Replicated, HideInInspector)
        glm::vec3 Euler{};
        BPROPERTY(Replicated, HideInInspector)
        glm::vec3 Scale{1.f};
        bool Predicted = false;
        BPROPERTY()
        float InterpolationDelay = 0.0f;
        BPROPERTY(Replicated, HideInInspector)
        int AcknowledgedInput = 0;
        NetTransform3DInterpolator Interpolator{};
        uint64_t LastSnapshotTick = 0;

        void LateUpdate(GameObject object)
        {
            if (!object.HasComponent<NetIdentity>()) return;
            const auto& identity = object.GetComponent<NetIdentity>();
            if (!identity.pScene) return;
            auto& transform = object.GetTransform();
            if (identity.IsAuthority())
            {
                Position = transform.GetLocalPosition();
                Euler = transform.GetLocalEulerRotation();
                Scale = transform.GetLocalScale();
            }
            else if (!Predicted)
            {
                const auto& driver = *identity.pScene->GetDriver();
                const auto tick = driver.GetServerTick();
                if (!tick)
                {
                    LastSnapshotTick = 0;
                    Interpolator.Reset();
                    return;
                }
                if (InterpolationDelay <= 0.f)
                {
                    if (transform.GetLocalPosition() != Position || transform.GetLocalEulerRotation() != Euler ||
                        transform.GetLocalScale() != Scale)
                        transform.SetLocalTransform(Position, Euler, Scale);
                    return;
                }
                if (tick != LastSnapshotTick)
                {
                    if (tick < LastSnapshotTick) Interpolator.Reset();
                    LastSnapshotTick = tick;
                    const bool teleport = glm::distance(transform.GetLocalPosition(), Position) > 4.f;
                    Interpolator.Push({tick, driver.GetSnapshotTimeMs() * .001, Position,
                        glm::quat(glm::radians(Euler)), Scale, teleport});
                }
                NetTransform3DSnapshot pose;
                Interpolator.SetInterpolationDelay(InterpolationDelay);
                if (Interpolator.Sample(driver.GetSmoothedRemoteTimeMs() * .001, pose))
                    transform.SetLocalTransform(pose.Position, pose.Rotation, pose.Scale);
            }
        }
    };
}
