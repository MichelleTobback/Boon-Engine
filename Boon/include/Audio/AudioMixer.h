#pragma once
#include <memory>
#include <vector>
#include <cstdint>

namespace Boon
{
    // Mono samples at SampleRate, normalized to [-1,1]. All calls on the game thread.
    class AudioMixer
    {
    public:
        static constexpr int SampleRate = 24000;
        using Clip = std::shared_ptr<const std::vector<float>>;
        using Voice = uint64_t;
        enum class Bus { Ambience, Effect };
        AudioMixer();
        ~AudioMixer();
        AudioMixer(const AudioMixer&) = delete;
        AudioMixer& operator=(const AudioMixer&) = delete;
        bool Open();
        void Close();
        void Update();
        void SetVolumes(float master, float ambience, float effects);
        Voice Play(Clip clip, Bus bus, float volume, bool loop = false, float fadeSeconds = 0);
        // Stereo output balance in [-1,1]. Zero preserves the original mono level.
        void Pan(Voice id, float balance);
        void Fade(Voice id, float volume, float seconds);
        void Stop(Voice id, float seconds = 0);
        void StopAll();
        void SetOcclusion(Voice id, float amount);
        bool IsPlaying(Voice id) const;
        // Global spatial effects.  The values are intentionally kept on the mixer so
        // callers can drive them even when the platform output is unavailable.
        void SetReverb(float send, float decaySeconds);
        float ReverbSend() const;
        float ReverbDecay() const;
        static float Attenuate(float distance, float halfDistance);
        // Same mixer can be rendered offline for deterministic testing.
        void Render(int16_t* output, int samples);
        void RenderStereo(int16_t* interleaved, int frames);
        uint64_t PlayedSamples() const;
    private:
        void Mix(int16_t* output, int frames, bool stereo);
        struct Impl;
        std::unique_ptr<Impl> data;
    };
}
