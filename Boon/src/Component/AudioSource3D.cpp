#include "Component/AudioSource3D.h"
#include "Scene/GameObject.h"

namespace Boon
{
    void AudioSource3D::Awake(GameObject)
    {
        Voice = 0;
        QueryIn = Obstruction = 0;
        StopRequested = Blocked = false;
        if (PlayOnAwake) Play();
    }

    void AudioSource3D::OnEndPlay(GameObject)
    {
        Pending.reset();
        Voice = 0;
        StopRequested = false;
    }

    void AudioSource3D::Play()
    {
        if (auto* asset = Sound.Get()) Play(asset->GetClip());
    }

    void AudioSource3D::Play(AudioMixer::Clip clip)
    {
        Pending = std::move(clip);
        StopRequested = true;
        QueryIn = 0;
    }

    void AudioSource3D::Stop()
    {
        Pending.reset();
        StopRequested = true;
    }
}
