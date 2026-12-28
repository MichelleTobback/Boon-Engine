#pragma once
#include "Asset/AssetSerializer.h"
#include "Audio/AudioMixer.h"
#include <cmath>

namespace Boon
{
    class AudioAsset final : public Asset
    {
    public:
        explicit AudioAsset(AssetHandle handle) : Asset(handle) {}
        AudioMixer::Clip GetClip() const { return m_Clip; }
        AudioMixer::Clip GetInstance() const { return m_Clip; }

    private:
        AudioMixer::Clip m_Clip;
        friend class AudioImporter;
        friend struct AssetSerializer<AudioAsset>;
    };

    template<> struct AssetTraits<AudioAsset>
    {
        static constexpr AssetType Type = AssetType::Audio;
        static constexpr const char* Name = "Audio";
    };

    template<> struct AssetSerializer<AudioAsset>
    {
        static AudioAsset* Load(Buffer& buffer, const AssetMeta& meta)
        {
            if (buffer.Size() < sizeof(uint32_t)) return nullptr;
            size_t cursor = 0;
            const auto bytes = buffer.Read<uint32_t>(cursor);
            if (!bytes || bytes != buffer.Size() - cursor || bytes % sizeof(float) || bytes > 64 * 1024 * 1024)
                return nullptr;
            auto samples = std::make_shared<std::vector<float>>(bytes / sizeof(float));
            buffer.ReadRaw(samples->data(), bytes, cursor);
            for (float sample : *samples)
                if (!std::isfinite(sample) || std::abs(sample) > 1.f) return nullptr;
            auto asset = std::make_unique<AudioAsset>(meta.uuid);
            asset->m_Clip = std::move(samples);
            return asset.release();
        }

        static Buffer Serialize(AudioAsset* asset)
        {
            Buffer result;
            if (!asset || !asset->m_Clip) return result;
            const uint32_t bytes = uint32_t(asset->m_Clip->size() * sizeof(float));
            result.Write(bytes);
            result.WriteRaw(asset->m_Clip->data(), bytes);
            return result;
        }
    };
}
