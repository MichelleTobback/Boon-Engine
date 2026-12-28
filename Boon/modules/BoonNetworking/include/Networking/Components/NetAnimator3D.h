#pragma once
#include "Networking/NetIdentity.h"
#include "Networking/NetScene.h"
#include "Networking/NetDriver.h"
#include "Component/MeshRendererComponent.h"
#include "Component/SkeletalAnimatorComponent.h"
#include <algorithm>
#include <type_traits>

namespace Boon
{
    // One reflected property keeps the transition and both clip clocks atomic.
    struct AnimationFrame3D
    {
        int State = -1, Clip = -1, Previous = -1, Flags = 0;
        float Time = 0, Speed = 1, PreviousTime = 0, PreviousSpeed = 1;
        float Duration = 0, Elapsed = 0;
    };
    static_assert(std::is_trivially_copyable_v<AnimationFrame3D>);

    BCLASS(Name = "Network animator 3D")
    struct NetAnimator3D
    {
        BPROPERTY(Replicated, HideInInspector)
        AnimationFrame3D Playback;
        uint32_t LastTick = 0;

        void LateUpdate(GameObject object)
        {
            if (!object.HasComponent<NetIdentity>() || !object.HasComponent<SkeletalAnimatorComponent>()) return;
            auto& identity = object.GetComponent<NetIdentity>();
            auto& anim = object.GetComponent<SkeletalAnimatorComponent>();
            anim.Remote = identity.pScene && !identity.IsAuthority();
            if (!identity.pScene) { LastTick = 0; return; }
            if (identity.IsAuthority())
            {
                Playback = {anim.State, anim.Clip, anim.PreviousClip,
                    int(anim.Playing) | (int(anim.Loop) << 1) | (int(anim.PreviousLoop) << 2),
                    anim.Time, anim.Speed, anim.PreviousTime, anim.PreviousSpeed, anim.BlendDuration, anim.BlendElapsed};
                return;
            }
            const auto& driver = *identity.pScene->GetDriver();
            const auto tick = driver.GetServerTick();
            if (!tick) { LastTick = 0; return; }
            if (tick == LastTick || !object.HasComponent<MeshRendererComponent>()) return;
            auto* mesh = object.GetComponent<MeshRendererComponent>().Mesh.Get();
            if (!mesh) return;
            const auto& rig = mesh->GetSkeleton();
            const int count = int(rig.Clips.size());
            if (Playback.Clip < 0 || Playback.Clip >= count || Playback.Previous >= count ||
                !std::isfinite(Playback.Time + Playback.Speed + Playback.PreviousTime + Playback.PreviousSpeed +
                    Playback.Duration + Playback.Elapsed)) return;
            LastTick = tick;
            anim.State = Playback.State;
            anim.Clip = Playback.Clip;
            anim.PreviousClip = Playback.Previous;
            anim.Playing = (Playback.Flags & 1) != 0;
            anim.Loop = (Playback.Flags & 2) != 0;
            anim.PreviousLoop = (Playback.Flags & 4) != 0;
            anim.Time = Playback.Time;
            anim.Speed = Playback.Speed;
            anim.PreviousTime = Playback.PreviousTime;
            anim.PreviousSpeed = Playback.PreviousSpeed;
            anim.BlendDuration = Playback.Duration;
            anim.BlendElapsed = Playback.Elapsed;
            // Phase-correct on receipt, then keep playing locally between snapshots.
            const double age = driver.GetSmoothedRemoteTimeMs() - driver.GetSnapshotTimeMs();
            anim.Advance(rig, float(std::clamp(age, 0., 250.) * .001));
        }
    };
}
