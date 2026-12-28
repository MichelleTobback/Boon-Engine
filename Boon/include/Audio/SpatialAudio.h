#pragma once
#include "Audio/AudioMixer.h"
#include "Scene/GameObjectID.h"
#include <unordered_map>

namespace Boon
{
    class Scene;
    class SpatialAudio
    {
    public:
        AudioMixer Mixer;
        void Update(Scene& scene, float dt);
        static void UpdateScene(Scene& scene, std::unique_ptr<SpatialAudio>& playback);

    private:
        std::unordered_map<GameObjectID, AudioMixer::Voice> m_Voices;
        bool m_Online = false;
        float m_OfflineFrames = 0;
    };
}
