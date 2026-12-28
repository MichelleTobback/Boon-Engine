#pragma once
#include "Core/Boon.h"
#include "Asset/AnimationControllerAsset.h"
#include "Asset/AssetRef.h"
#include "Asset/SkeletalAnimation.h"

namespace Boon
{
    struct SkeletalAnimation;
    class GameObject;
    BCLASS(Name = "Skeletal animator")
    struct SkeletalAnimatorComponent final
    {
        BPROPERTY()
        int Clip = 0;
        BPROPERTY()
        float Time = 0.f;
        BPROPERTY()
        float Speed = 1.f;
        BPROPERTY()
        bool Playing = true;
        BPROPERTY()
        bool Loop = true;
        BPROPERTY()
        AssetRef<AnimationControllerAsset> Controller;
        BPROPERTY()
        bool ExtractRootMotion = false;
        BPROPERTY()
        int RootMotionNode = 0;
        BPROPERTY()
        bool ApplyRootMotion = false;
        int State = -1;
        int PreviousClip = -1;
        float PreviousTime = 0.f, BlendDuration = 0.f, BlendElapsed = 0.f, PreviousSpeed = 1.f;
        bool PreviousLoop = true;
        bool Remote = false;
        glm::vec3 RootMotionDelta{0.f};

        void Update(GameObject owner);
        void Advance(const SkeletalAnimation& rig, float dt);
        bool Enter(const SkeletalAnimation& rig, int state, float fade);
        bool Trigger(GameObject owner, std::string_view event);
        void Play(int clip);
        void Pause();
        void Seek(float seconds);
        void CrossFade(int clip, float seconds);
        void SamplePose(const SkeletalAnimation& rig, std::vector<glm::mat4>& palette, std::vector<glm::mat4>* nodes = nullptr) const;
    };
}
