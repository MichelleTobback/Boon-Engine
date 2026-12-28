#include "Asset/TextureAsset.h"

#include <filesystem>
#include <fstream>

#define STB_IMAGE_IMPLEMENTATION
#include <stb_image.h>

using namespace Boon;

std::shared_ptr<Texture2D> Texture2DAsset::GetSurfaceInstance(bool color)
{
    auto& view = m_Surface[color ? 1 : 0];
    if (!view)
    {
        auto desc = m_Desc;
        desc.GenerateMips = true;
        desc.MinFilter = desc.MagFilter = ImageFilter::Linear;
        if (color && desc.Format == ImageFormat::RGB8) desc.Format = ImageFormat::SRGB8;
        if (color && desc.Format == ImageFormat::RGBA8) desc.Format = ImageFormat::SRGBA8;
        view = Texture2D::Create(desc);
        view->SetData(m_Data);
    }
    return view;
}
