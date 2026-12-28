#pragma once
#include "Core/Boon.h"
#include "Asset/AssetRef.h"
#include "Asset/AudioAsset.h"

namespace Boon
{
    class GameObject;

    BCLASS(Name = "Audio source 3D")
    struct AudioSource3D final
    {
        BPROPERTY()
        AssetRef<AudioAsset> Sound;
        BPROPERTY()
        bool PlayOnAwake = false;
        BPROPERTY()
        bool Loop = false;
        BPROPERTY()
        float Volume = 1.f;
        BPROPERTY()
        float HalfDistance = 3.f;
        BPROPERTY()
        float MaxDistance = 30.f;
        BPROPERTY()
        bool Occlusion = true;
        BPROPERTY()
        int OcclusionMask = 65535;
        BPROPERTY()
        bool Ambience = false;

        void Awake(GameObject owner);
        void OnEndPlay(GameObject owner);
        void Play();
        void Play(AudioMixer::Clip clip);
        void Stop();
        bool IsPlaying() const { return Voice != 0; }

        AudioMixer::Clip Pending;
        AudioMixer::Voice Voice = 0;
        bool StopRequested = false, Blocked = false;
        float QueryIn = 0, Obstruction = 0;
    };
}
