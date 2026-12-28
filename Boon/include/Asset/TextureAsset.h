#pragma once

#include "Asset/Asset.h"
#include "Asset/AssetMeta.h"
#include "Asset/AssetSerializer.h"
#include "Asset/AssetTraits.h"
#include "Core/Memory/Buffer.h"
#include "Renderer/Texture.h"
#include "Renderer/Material.h"

#include <memory>

namespace Boon
{
    class Texture2DAsset : public Asset
    {
    public:
        using Type = Texture2D;

        explicit Texture2DAsset(AssetHandle handle)
            : Asset(handle)
        {
        }

        std::shared_ptr<Texture2D> GetInstance()
        {
            if (!m_RuntimeTexture)
                CreateRuntimeTexture();

            return m_RuntimeTexture;
        }

        // Material maps can share an asset with a sprite or with another
        // map of a different transfer function. Keep separate lazy GPU views.
        std::shared_ptr<Texture2D> GetSurfaceInstance(bool color);

        uint32_t GetWidth() const { return m_Desc.Width; }
        uint32_t GetHeight() const { return m_Desc.Height; }
        const Buffer& GetPixelData() const { return m_Data; }
        const TextureDescriptor& GetDescriptor() const { return m_Desc; }

        void SetDefaultMaterial(const std::shared_ptr<Material>& material)
        {
            m_DefaultMaterial = material;
        }

        std::shared_ptr<Material> GetDefaultMaterial() const
        {
            return m_DefaultMaterial;
        }

    private:
        void CreateRuntimeTexture()
        {
            m_RuntimeTexture = Texture2D::Create(m_Desc);
            m_RuntimeTexture->SetData(m_Data);
        }

    private:
        TextureDescriptor m_Desc{};
        Buffer m_Data{};
        std::shared_ptr<Texture2D> m_RuntimeTexture = nullptr;
        std::shared_ptr<Texture2D> m_Surface[2];
        std::shared_ptr<Material> m_DefaultMaterial = nullptr;

        friend class Texture2DImporter;
        friend struct AssetSerializer<Texture2DAsset>;
    };

    template<>
    struct AssetTraits<Texture2DAsset>
    {
        static constexpr AssetType Type = AssetType::Texture;
        static constexpr const char* Name = "Texture2D";
    };

    template<>
    struct AssetSerializer<Texture2DAsset>
    {
        static Texture2DAsset* Load(Buffer& buffer, const AssetMeta& meta)
        {
            if (buffer.Size() < sizeof(TextureDescriptor) + sizeof(uint32_t)) return nullptr;
            size_t cursor = 0;
            auto desc = buffer.Read<TextureDescriptor>(cursor);
            const auto channels = buffer.Read<uint32_t>(cursor);
            const bool hdr = desc.Format == ImageFormat::RGBA32F;
            if ((channels != 3 && channels != 4) || (hdr && channels != 4)) return nullptr;
            if (!hdr) desc.Format = channels == 3 ? ImageFormat::RGB8 : ImageFormat::RGBA8;

            const size_t stride = channels * (hdr ? sizeof(float) : sizeof(uint8_t));
            const size_t remaining = buffer.Size() - cursor;
            if (!desc.Width || !desc.Height || remaining % stride ||
                uint64_t(desc.Width) * desc.Height != remaining / stride) return nullptr;

            auto asset = std::make_unique<Texture2DAsset>(meta.uuid);
            asset->m_Desc = desc;
            asset->m_Data = Buffer(buffer.DataAt(cursor), remaining);
            return asset.release();
        }

        static Buffer Serialize(Texture2DAsset* asset)
        {
            Buffer out;

            out.Write(asset->m_Desc);

            uint32_t channels = 4;
            if (asset->m_Desc.Format == ImageFormat::RGB8)
                channels = 3;

            out.Write(channels);
            out.WriteRaw(asset->GetPixelData().Data(), asset->GetPixelData().Size());

            return out;
        }
    };
}
