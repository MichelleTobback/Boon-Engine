#include "Audio/SpatialAudio.h"
#include "Component/AudioListener3D.h"
#include "Component/AudioSource3D.h"
#include "Component/AudioReverbZone3D.h"
#include "Component/TransformComponent.h"
#include "Scene/GameObject.h"
#include "Physics/Physics3D.h"
#include "Core/Time.h"
#include <algorithm>
#include <array>
#include <cmath>

namespace Boon
{
    void SpatialAudio::UpdateScene(Scene& scene, std::unique_ptr<SpatialAudio>& playback)
    {
        auto& registry = scene.GetRegistry();
        auto listeners = registry.view<AudioListener3D, TransformComponent>();
        const bool active = std::any_of(listeners.begin(), listeners.end(),
            [&](auto id) { return listeners.get<AudioListener3D>(id).Active; });
        if (registry.view<AudioSource3D>().empty() || !active)
        {
            if (playback) playback->Update(scene, 0.f);
            playback.reset();
            return;
        }
        if (!playback)
        {
            playback = std::make_unique<SpatialAudio>();
            playback->m_Online = playback->Mixer.Open();
        }
        const float dt = scene.GetTime().GetDeltaTime();
        playback->Update(scene, dt);
        if (playback->m_Online) playback->Mixer.Update();
        else
        {
            // Advance one-shots and release voices when no device is available.
            std::array<int16_t, 1024> scratch{};
            playback->m_OfflineFrames += std::clamp(dt, 0.f, .25f) * AudioMixer::SampleRate;
            while (playback->m_OfflineFrames >= 1)
            {
                const int frames = std::min(512, int(playback->m_OfflineFrames));
                playback->Mixer.RenderStereo(scratch.data(), frames);
                playback->m_OfflineFrames -= frames;
            }
        }
    }

    void SpatialAudio::Update(Scene& scene, float dt)
    {
        auto& registry = scene.GetRegistry();
        auto listeners = registry.view<AudioListener3D, TransformComponent>();
        GameObjectID listener = NullGameObject;
        for (auto id : listeners)
            if (listeners.get<AudioListener3D>(id).Active) { listener = id; break; }
        std::erase_if(m_Voices, [&](const auto& entry) {
            auto* src = registry.try_get<AudioSource3D>(entry.first);
            if (src && src->Voice == entry.second && Mixer.IsPlaying(entry.second) && listener != NullGameObject)
                return false;
            Mixer.Stop(entry.second);
            if (src && src->Voice == entry.second)
            {
                src->Voice = 0;
                if (listener == NullGameObject && src->Loop && !src->StopRequested && !src->Pending)
                    src->Play();
            }
            return true;
        });
        if (listener == NullGameObject) return;

        auto& ear = listeners.get<TransformComponent>(listener);
        const auto origin = ear.GetWorldPosition();
        const auto right = ear.GetWorldRotation() * glm::vec3(1, 0, 0);
        float send = 0, decay = Mixer.ReverbDecay();
        auto zones = registry.view<AudioReverbZone3D, TransformComponent>();
        for (auto id : zones)
        {
            auto& zone = zones.get<AudioReverbZone3D>(id);
            const auto& world = zones.get<TransformComponent>(id).GetWorld();
            if (std::abs(glm::determinant(world)) < 1e-8f) continue;
            const float amount = zone.Send * zone.Weight(glm::inverse(world) * glm::vec4(origin, 1));
            if (amount > send) { send = amount; decay = zone.DecaySeconds; }
        }
        Mixer.SetReverb(send, decay);
        auto sources = registry.view<AudioSource3D, TransformComponent>();
        for (auto id : sources)
        {
            auto& src = sources.get<AudioSource3D>(id);
            if (src.StopRequested)
            {
                Mixer.Stop(src.Voice);
                src.Voice = 0;
                src.StopRequested = false;
            }
            if (src.Pending)
            {
                src.Voice = Mixer.Play(std::move(src.Pending),
                    src.Ambience ? AudioMixer::Bus::Ambience : AudioMixer::Bus::Effect, 0, src.Loop);
                if (src.Voice) m_Voices[id] = src.Voice;
            }
            if (!src.Voice) continue;
            const auto delta = sources.get<TransformComponent>(id).GetWorldPosition() - origin;
            const float distance = glm::length(delta);
            const float range = std::max(.01f, src.MaxDistance);
            src.QueryIn -= dt;
            if (!src.Occlusion || distance < .001f || distance >= range) src.Blocked = false;
            else if (src.QueryIn <= 0)
            {
                // Ignore the listener body and allow a hit on the emitter itself.
                const auto hit = Physics3D::Raycast(scene, origin, delta, distance, {src.OcclusionMask, listener});
                src.Blocked = hit.Entity != NullGameObject && hit.Entity != id;
                src.QueryIn = .08f;
            }
            src.Obstruction = glm::mix(src.Obstruction, src.Blocked ? 1.f : 0.f, 1.f - std::exp(-dt * 14.f));
            const float fade = 1.f - glm::smoothstep(.85f * range, range, distance);
            const float level = src.Volume * fade * AudioMixer::Attenuate(distance, src.HalfDistance);
            Mixer.Pan(src.Voice, distance > .001f ? glm::dot(right, delta) / distance : 0.f);
            Mixer.SetOcclusion(src.Voice, src.Obstruction);
            Mixer.Fade(src.Voice, level * (1.f - .68f * src.Obstruction), .015f);
        }
    }
}
