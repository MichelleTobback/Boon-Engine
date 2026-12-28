#include "Audio/AudioMixer.h"
#include <algorithm>
#include <array>
#include <cmath>
#ifdef _WIN32
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <mmsystem.h>
#pragma comment(lib, "winmm.lib")
#endif

namespace Boon
{
    struct AudioMixer::Impl
    {
        struct Channel
        {
            Voice id = 0;
            Clip clip;
            size_t cursor = 0;
            Bus bus{};
            bool loop = false, stopping = false;
            float gain = 0, target = 0, pan = 0, lp = 0, lpTarget = 0;
            int ramp = 0;
            void Set(float volume, float seconds)
            {
                volume = std::clamp(volume, 0.f, 1.f);
                if (target == volume && seconds > 0) return;
                target = volume;
                ramp = int(std::clamp(seconds,0.f,60.f)*SampleRate);
                if (!ramp) gain = target;
            }
        };
        std::array<Channel,32> channels{};
        Voice next = 0;
        float master = 1, ambience = 1, effects = 1;
        // Four unequal feedback delay lines. The feedback gain is derived
        // from the round-trip length and requested time to decay by 60 dB.
        struct Delay
        {
            std::array<float, 1093> samples{};
            size_t length, cursor = 0;
            float feedback = 0;
            float Read() const { return samples[cursor]; }
            void Write(float input)
            {
                samples[cursor] = input;
                cursor = (cursor + 1) % length;
            }
        };
        std::array<Delay, 4> room{{{{}, 631}, {{}, 743}, {{}, 887}, {{}, 1093}}};
        float reverbSend = 0, reverbDecay = 0, currentSend = 0;
#ifdef _WIN32
        HWAVEOUT device = nullptr;
        struct Block { WAVEHDR header{}; int16_t pcm[1024]{}; };
        std::array<Block,4> queue{};
        size_t head = 0;
#endif
    };

    AudioMixer::AudioMixer() : data(std::make_unique<Impl>()) {}
    AudioMixer::~AudioMixer() { Close(); }

    bool AudioMixer::Open()
    {
#ifdef _WIN32
        if (data->device) return true;
        WAVEFORMATEX fmt{WAVE_FORMAT_PCM,2,SampleRate,SampleRate*4,4,16,0};
        if (waveOutOpen(&data->device,WAVE_MAPPER,&fmt,0,0,CALLBACK_NULL) != MMSYSERR_NOERROR)
        {
            data->device = nullptr;
            return false;
        }
        data->head = 0;
        for (auto& block : data->queue)
        {
            auto& h = block.header;
            h = {};
            h.lpData = reinterpret_cast<char*>(block.pcm);
            h.dwBufferLength = sizeof(block.pcm);
            if (waveOutPrepareHeader(data->device,&h,sizeof(h)) != MMSYSERR_NOERROR)
            {
                Close();
                return false;
            }
        }
        return true;
#else
        return false;
#endif
    }

    void AudioMixer::Close()
    {
        StopAll();
#ifdef _WIN32
        if (!data->device) return;
        waveOutReset(data->device);
        for (auto& block : data->queue)
            if (block.header.dwFlags & WHDR_PREPARED)
                waveOutUnprepareHeader(data->device,&block.header,sizeof(WAVEHDR));
        waveOutClose(data->device);
        data->device = nullptr;
#endif
    }

    void AudioMixer::SetVolumes(float master, float ambience, float effects)
    {
        data->master = std::clamp(master,0.f,1.f);
        data->ambience = std::clamp(ambience,0.f,1.f);
        data->effects = std::clamp(effects,0.f,1.f);
    }

    float AudioMixer::Attenuate(float distance, float halfDistance)
    {
        float r = distance / std::max(.01f,halfDistance);
        return 1.f / (1.f + r*r);
    }

    AudioMixer::Voice AudioMixer::Play(Clip clip, Bus bus, float volume, bool loop, float fadeSeconds)
    {
        if (!clip || clip->empty()) return 0;
        for (auto& c : data->channels)
        {
            if (c.clip) continue;
            c = {};
            c.clip = std::move(clip);
            c.bus = bus;
            c.loop = loop;
            c.Set(volume,fadeSeconds);
            return c.id = ++data->next;
        }
        return 0;
    }

    void AudioMixer::Pan(Voice id, float balance)
    {
        for (auto& c : data->channels)
            if (c.clip && c.id==id) c.pan = std::clamp(balance,-1.f,1.f);
    }

    void AudioMixer::Fade(Voice id, float volume, float seconds)
    {
        for (auto& c : data->channels)
            if (c.clip && c.id == id && !c.stopping) c.Set(volume,seconds);
    }

    void AudioMixer::Stop(Voice id, float seconds)
    {
        for (auto& c : data->channels)
            if (c.clip && c.id == id)
            {
                c.Set(0,seconds);
                c.stopping = true;
                if (!c.ramp) c = {};
            }
    }

    void AudioMixer::StopAll()
    {
        data->channels = {};
        for (auto& line : data->room)
        {
            line.samples.fill(0);
            line.cursor = 0;
        }
        data->currentSend = 0;
    }

    void AudioMixer::SetOcclusion(Voice id, float amount)
    {
        for (auto& c : data->channels)
            if (c.clip && c.id == id) c.lpTarget = std::clamp(amount, 0.f, 1.f);
    }

    bool AudioMixer::IsPlaying(Voice id) const
    {
        for (const auto& c : data->channels)
            if (c.clip && c.id == id) return true;
        return false;
    }

    void AudioMixer::SetReverb(float send, float decaySeconds)
    {
        data->reverbSend = std::clamp(send, 0.f, 1.f);
        decaySeconds = std::clamp(decaySeconds, .05f, 10.f);
        if (decaySeconds == data->reverbDecay) return;
        data->reverbDecay = decaySeconds;
        for (auto& line : data->room)
            line.feedback = std::pow(.001f, float(line.length) / (SampleRate * decaySeconds));
    }

    float AudioMixer::ReverbSend() const { return data->reverbSend; }
    float AudioMixer::ReverbDecay() const { return data->reverbDecay; }

    void AudioMixer::Render(int16_t* output, int samples) { Mix(output,samples,false); }
    void AudioMixer::RenderStereo(int16_t* output, int frames) { Mix(output,frames,true); }

    void AudioMixer::Mix(int16_t* output, int samples, bool stereo)
    {
        for (int i=0; i<samples; ++i)
        {
            float left = 0, right = 0;
            for (auto& c : data->channels)
            {
                if (!c.clip) continue;
                if (c.ramp)
                {
                    c.gain += (c.target-c.gain)/c.ramp;
                    --c.ramp;
                }
                float raw = (*c.clip)[c.cursor++] * c.gain * (c.bus == Bus::Ambience ? data->ambience : data->effects);
                // The filter state contains only audio. A silent input cannot
                // acquire a DC offset when the occlusion control changes.
                const float sample = raw + c.lpTarget * .86f * (c.lp - raw);
                c.lp = sample;
                left += sample*(stereo ? 1-std::max(0.f,c.pan) : 1);
                right += sample*(1+std::min(0.f,c.pan));
                if (c.cursor == c.clip->size()) c.cursor = 0;
                if ((!c.cursor && !c.loop) || (c.stopping && !c.ramp)) c = {};
            }
            data->currentSend += (data->reverbSend - data->currentSend) * .004f;
            auto& room = data->room;
            const float a = room[0].Read(), b = room[1].Read();
            const float c = room[2].Read(), d = room[3].Read();
            const float input = (left + (stereo ? right : left)) * .25f * data->currentSend;
            // Orthonormal feedback scatters the return across all four delays.
            const float sum = .5f * (a + b + c + d);
            for (auto& line : room) line.Write(input + (line.Read() - sum) * line.feedback);
            left += a + c;
            right += b + d;
            *output++ = int16_t(std::clamp(left*data->master,-1.f,1.f)*32767.f);
            if (stereo) *output++ = int16_t(std::clamp(right*data->master,-1.f,1.f)*32767.f);
        }
    }

    uint64_t AudioMixer::PlayedSamples() const
    {
#ifdef _WIN32
        MMTIME pos{};
        pos.wType = TIME_SAMPLES;
        if (data->device && waveOutGetPosition(data->device,&pos,sizeof(pos)) == MMSYSERR_NOERROR)
        {
            if (pos.wType == TIME_SAMPLES) return pos.u.sample;
            if (pos.wType == TIME_BYTES) return pos.u.cb/4;
            if (pos.wType == TIME_MS) return uint64_t(pos.u.ms)*SampleRate/1000;
        }
#endif
        return 0;
    }

    void AudioMixer::Update()
    {
#ifdef _WIN32
        if (!data->device) return;
        for (size_t i=0; i<data->queue.size(); ++i)
        {
            auto& block = data->queue[data->head];
            auto& h = block.header;
            if (h.dwFlags & WHDR_INQUEUE) break;
            RenderStereo(block.pcm,int(std::size(block.pcm))/2);
            if (waveOutWrite(data->device,&h,sizeof(h)) != MMSYSERR_NOERROR)
            {
                Close();
                return;
            }
            data->head = (data->head+1)%data->queue.size();
        }
#endif
    }
}
