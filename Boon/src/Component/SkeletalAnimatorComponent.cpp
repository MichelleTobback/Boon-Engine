#include "Component/SkeletalAnimatorComponent.h"
#include "Component/MeshRendererComponent.h"
#include "Core/Time.h"
#include "Scene/GameObject.h"
#include <algorithm>
#include <cmath>

namespace Boon
{
    namespace
    {
        void AdvanceClock(float& time, float delta, float duration, bool loop)
        {
            time += delta;
            if (!loop) time = std::clamp(time, 0.f, duration);
            else
            {
                time = std::fmod(time, duration);
                if (time < 0) time += duration;
            }
        }
    }

    bool SkeletalAnimatorComponent::Enter(const SkeletalAnimation& rig, int state, float fade)
    {
        const auto* graph = Controller.Get();
        if (!graph || state < 0 || state >= int(graph->States.size())) return false;
        const auto& target = graph->States[state];
        for (int i = 0; i < int(rig.Clips.size()); ++i)
        {
            if (rig.Clips[i].Name != target.Clip) continue;
            CrossFade(i, fade);
            State = state;
            Speed = target.Speed;
            Loop = target.Loop;
            if (Speed < 0) Time = rig.Clips[i].Duration;
            return true;
        }
        return false;
    }

    bool SkeletalAnimatorComponent::Trigger(GameObject owner, std::string_view event)
    {
        if (Remote || !owner.IsValid() || !owner.HasComponent<MeshRendererComponent>()) return false;
        auto* mesh = owner.GetComponent<MeshRendererComponent>().Mesh.Get();
        auto* graph = Controller.Get();
        if (!mesh || !graph) return false;
        if (State == -1 && !Enter(mesh->GetSkeleton(), 0, 0)) return false;
        auto* edge = graph->Transition(State, event);
        return edge && Enter(mesh->GetSkeleton(), edge->Target, edge->Duration);
    }

    void SkeletalAnimatorComponent::Update(GameObject owner)
    {
        RootMotionDelta = {};
        if (!owner.HasComponent<MeshRendererComponent>()) return;
        auto* mesh = owner.GetComponent<MeshRendererComponent>().Mesh.Get();
        if (!mesh) return;
        const auto& rig = mesh->GetSkeleton();
        if (!Remote && Controller && State == -1) Enter(rig, 0, 0);
        const bool running = Playing;
        Advance(rig, owner.GetScene()->GetTime().GetDeltaTime());
        if (Remote) return;
        if (ApplyRootMotion && ExtractRootMotion)
        {
            auto& t = owner.GetTransform();
            t.SetLocalPosition(t.GetLocalPosition() + t.GetLocalRotation() * (t.GetLocalScale() * RootMotionDelta));
        }
        if (running && !Playing && !Loop && State >= 0) Trigger(owner, "finished");
    }

    void SkeletalAnimatorComponent::Advance(const SkeletalAnimation& rig, float dt)
    {
        RootMotionDelta = {};
        if (!Playing || Clip < 0 || Clip >= int(rig.Clips.size()) || !std::isfinite(Time) ||
            !std::isfinite(dt * Speed) || dt < 0.f) return;
        const float duration = rig.Clips[Clip].Duration;
        if (duration <= 0) { Time = 0; Playing = false; return; }
        const float step = dt * Speed;
        if (ExtractRootMotion && !Remote)
            RootMotionDelta = rig.RootTravel({Clip, Time, Loop}, step, RootMotionNode);
        AdvanceClock(Time, step, duration, Loop);
        if (!Loop && ((Speed >= 0 && Time >= duration) || (Speed < 0 && Time <= 0))) Playing = false;
        if (PreviousClip < 0 || PreviousClip >= int(rig.Clips.size()) || BlendDuration <= 0) return;
        const float oldDuration = rig.Clips[PreviousClip].Duration;
        const float oldStep = dt * PreviousSpeed;
        if (ExtractRootMotion && !Remote)
        {
            auto source = rig.RootTravel({PreviousClip, PreviousTime, PreviousLoop}, oldStep, RootMotionNode);
            RootMotionDelta = glm::mix(source, RootMotionDelta, std::min(1.f, (BlendElapsed + dt * .5f) / BlendDuration));
        }
        if (oldDuration > 0) AdvanceClock(PreviousTime, oldStep, oldDuration, PreviousLoop);
        BlendElapsed = std::min(BlendDuration, BlendElapsed + dt);
        if (BlendElapsed >= BlendDuration || !Playing) PreviousClip = -1;
    }

    void SkeletalAnimatorComponent::Play(int clip) { CrossFade(clip, 0); }
    void SkeletalAnimatorComponent::Pause() { Playing = false; }

    void SkeletalAnimatorComponent::Seek(float seconds)
    {
        if (std::isfinite(seconds)) Time = std::max(0.f, seconds);
        PreviousClip = -1;
        RootMotionDelta = {};
    }

    void SkeletalAnimatorComponent::CrossFade(int clip, float seconds)
    {
        PreviousClip = seconds > 0 ? Clip : -1;
        PreviousTime = Time;
        PreviousSpeed = Speed;
        PreviousLoop = Loop;
        Clip = std::max(0, clip);
        State = -2; // direct playback until an explicit controller entry
        Time = 0;
        BlendDuration = std::max(0.f, seconds);
        BlendElapsed = 0;
        Playing = true;
    }

    void SkeletalAnimatorComponent::SamplePose(const SkeletalAnimation& rig, std::vector<glm::mat4>& palette,
        std::vector<glm::mat4>* nodes) const
    {
        rig.Evaluate({Clip, Time, Loop}, {PreviousClip, PreviousTime, PreviousLoop},
            BlendDuration > 0 ? BlendElapsed / BlendDuration : 1.f,
            ExtractRootMotion ? RootMotionNode : -1, palette, nodes);
    }
}
