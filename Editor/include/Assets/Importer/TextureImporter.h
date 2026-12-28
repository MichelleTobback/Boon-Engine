#pragma once

#include "Assets/Importer/AssetImporter.h"
#include "Asset/Runtime/BAssetFile.h"
#include "Asset/TextureAsset.h"

#include <stb_image.h>
#include <algorithm>
#include <cctype>

namespace Boon
{
    class Texture2DImporter : public AssetImporter
    {
    public:
        using AssetType = Texture2DAsset;

        virtual ~Texture2DImporter() = default;

        virtual bool ImportToBAsset(
            AssetLibrary& assetLib,
            const std::filesystem::path& sourcePath, 
            const std::filesystem::path& exportPath, 
            AssetMeta& meta) override
        {
            TextureDescriptor desc{};

            int width = 0;
            int height = 0;
            int channels = 0;

            stbi_set_flip_vertically_on_load(1);
            auto extension = sourcePath.extension().string();
            std::transform(extension.begin(), extension.end(), extension.begin(),
                [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
            if (extension == ".hdr")
            {
                if (!stbi_is_hdr(sourcePath.string().c_str())) return false;
                float* hdr = stbi_loadf(sourcePath.string().c_str(), &width, &height, &channels, 4);
                if (!hdr || width <= 0 || height <= 0) { stbi_image_free(hdr); return false; }
                Texture2DAsset asset(meta.uuid);
                asset.m_Desc.Width = static_cast<uint32_t>(width);
                asset.m_Desc.Height = static_cast<uint32_t>(height);
                asset.m_Desc.Format = ImageFormat::RGBA32F;
                const size_t bytes = size_t(width) * size_t(height) * 4u * sizeof(float);
                asset.m_Data = Buffer(hdr, bytes);
                stbi_image_free(hdr);
                return BAssetFile::Write(exportPath, meta, AssetSerializer<Texture2DAsset>::Serialize(&asset));
            }
            stbi_uc* data = stbi_load(sourcePath.string().c_str(), &width, &height, &channels, 0);
            if (!data)
                return false;

            // Scalar maps such as occlusion often arrive as grayscale PNGs.
            if (channels < 3)
            {
                stbi_image_free(data);
                data = stbi_load(sourcePath.string().c_str(), &width, &height, &channels, STBI_rgb_alpha);
                if (!data) return false;
                channels = 4;
            }

            desc.Width = static_cast<uint32_t>(width);
            desc.Height = static_cast<uint32_t>(height);
            desc.Format = channels == 4 ? ImageFormat::RGBA8 : ImageFormat::RGB8;

            Texture2DAsset asset(meta.uuid);
            asset.m_Desc = desc;
            asset.m_Data = Buffer(data, static_cast<size_t>(desc.Width) * static_cast<size_t>(desc.Height) * static_cast<size_t>(channels));

            stbi_image_free(data);

            Buffer payload = AssetSerializer<Texture2DAsset>::Serialize(&asset);
            return BAssetFile::Write(exportPath, meta, payload);
        }

        std::vector<std::string> GetExtensions() const override
        {
            return { ".png", ".jpg", ".jpeg", ".hdr" };
        }
    };
}
