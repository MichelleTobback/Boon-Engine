#pragma once
#include "Assets/Importer/AssetImporter.h"
#include "Asset/AudioAsset.h"
#include "Asset/Runtime/BAssetFile.h"
#include <fstream>
#include <algorithm>
#include <cstring>

namespace Boon
{
    class AudioImporter final : public AssetImporter
    {
    public:
        using AssetType = AudioAsset;
        std::vector<std::string> GetExtensions() const override { return {".wav"}; }

        bool ImportToBAsset(AssetLibrary&, const std::filesystem::path& source,
            const std::filesystem::path& output, AssetMeta& meta) override
        {
            std::ifstream file(source, std::ios::binary | std::ios::ate);
            const auto bytes = file.tellg();
            if (bytes < 44 || bytes > 128 * 1024 * 1024) return false;
            std::vector<uint8_t> data(static_cast<size_t>(bytes));
            if (!file.seekg(0).read(reinterpret_cast<char*>(data.data()), bytes)) return false;
            auto read = [&](size_t offset, auto& value) { std::memcpy(&value, data.data() + offset, sizeof(value)); };
            uint32_t riffSize;
            read(4, riffSize);
            if (std::memcmp(data.data(), "RIFF", 4) || std::memcmp(data.data() + 8, "WAVE", 4) ||
                riffSize != data.size() - 8) return false;

            uint16_t channels = 0, format = 0, bits = 0, align = 0;
            uint32_t rate = 0, length = 0;
            size_t pcm = 0;
            for (size_t p = 12; p + 8 <= data.size();)
            {
                uint32_t size;
                read(p + 4, size);
                if (size > data.size() - p - 8) return false;
                if (!std::memcmp(data.data() + p, "fmt ", 4))
                {
                    if (size < 16) return false;
                    read(p + 8, format);
                    read(p + 10, channels);
                    read(p + 12, rate);
                    read(p + 20, align);
                    read(p + 22, bits);
                }
                else if (!std::memcmp(data.data() + p, "data", 4))
                {
                    pcm = p + 8;
                    length = size;
                }
                p += 8 + size + (size & 1);
            }
            if (format != 1 || channels < 1 || channels > 2 || bits != 16 || rate < 8000 || rate > 192000 ||
                align != channels * 2 || !length || length % align) return false;
            const size_t frames = length / align;
            const size_t count = size_t(uint64_t(frames) * AudioMixer::SampleRate / rate);
            if (!count || count > 16 * 1024 * 1024) return false;
            auto sample = [&](size_t index)
            {
                int sum = 0;
                for (int c = 0; c < channels; ++c)
                {
                    int16_t v;
                    read(pcm + index * align + c * 2, v);
                    sum += v;
                }
                return float(sum) / (channels * 32768.f);
            };
            auto clip = std::make_shared<std::vector<float>>(count);
            for (size_t i = 0; i < count; ++i)
            {
                const double position = double(i) * rate / AudioMixer::SampleRate;
                const size_t a = size_t(position), b = std::min(frames - 1, a + 1);
                const float first = sample(a);
                (*clip)[i] = first + (sample(b) - first) * float(position - a);
            }
            AudioAsset asset(meta.uuid);
            asset.m_Clip = std::move(clip);
            meta.dependencies.clear();
            return BAssetFile::Write(output, meta, AssetSerializer<AudioAsset>::Serialize(&asset));
        }
    };
}
