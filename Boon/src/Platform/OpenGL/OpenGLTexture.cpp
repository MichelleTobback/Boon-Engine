#include "OpenGLTexture.h"
#include <algorithm>
#include <cstring>

#include "Platform/OpenGL/Common/OpenGLHeaders.h"

using namespace Boon;

namespace Utils
{
    static GLenum ImageFormatToGLDataFormat(ImageFormat format)
    {
        switch (format)
        {
        case ImageFormat::SRGB8:
        case ImageFormat::RGB8:  return GL_RGB;
        case ImageFormat::RGBA8: return GL_RGBA;
        default:                 return GL_RGBA;
        }
    }

    static GLenum ImageFormatToGLInternalFormat(ImageFormat format)
    {
        switch (format)
        {
        case ImageFormat::SRGB8: return GL_SRGB8;
        case ImageFormat::SRGBA8: return GL_SRGB8_ALPHA8;
        case ImageFormat::RGBA32F: return GL_RGBA32F;
#if defined(BOON_PLATFORM_WEB) || defined(BOON_PLATFORM_ANDROID)
        case ImageFormat::RGB8:  return GL_RGB;
        case ImageFormat::RGBA8: return GL_RGBA;
#else
        case ImageFormat::RGB8:  return GL_RGB8;
        case ImageFormat::RGBA8: return GL_RGBA8;
#endif
        default:                 return GL_RGBA;
        }
    }

    static GLenum ImageFilterToGLFilter(ImageFilter filter, bool useMipMap = false)
    {
        switch (filter)
        {
        case ImageFilter::Nearest:
            return useMipMap ? GL_NEAREST_MIPMAP_NEAREST : GL_NEAREST;

        case ImageFilter::Linear:
            return useMipMap ? GL_LINEAR_MIPMAP_LINEAR : GL_LINEAR;

        default:
            return GL_LINEAR;
        }
    }
}

OpenGLTexture2D::OpenGLTexture2D(const TextureDescriptor& descriptor)
    : m_Descriptor{ descriptor }
{
    m_InternalFormat = Utils::ImageFormatToGLInternalFormat(m_Descriptor.Format);
    m_DataFormat = Utils::ImageFormatToGLDataFormat(m_Descriptor.Format);

    glGenTextures(1, &m_RendererID);
    glBindTexture(GL_TEXTURE_2D, m_RendererID);

    glTexImage2D(
        GL_TEXTURE_2D,
        0,
        static_cast<GLint>(m_InternalFormat),
        static_cast<GLsizei>(descriptor.Width),
        static_cast<GLsizei>(descriptor.Height),
        0,
        m_DataFormat,
        m_Descriptor.Format == ImageFormat::RGBA32F ? GL_FLOAT : GL_UNSIGNED_BYTE,
        nullptr);

    glTexParameteri(
        GL_TEXTURE_2D,
        GL_TEXTURE_MIN_FILTER,
        Utils::ImageFilterToGLFilter(descriptor.MinFilter, descriptor.GenerateMips));

    glTexParameteri(
        GL_TEXTURE_2D,
        GL_TEXTURE_MAG_FILTER,
        Utils::ImageFilterToGLFilter(descriptor.MagFilter));

    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, descriptor.GenerateMips ? GL_REPEAT : GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, descriptor.GenerateMips ? GL_REPEAT : GL_CLAMP_TO_EDGE);

    glBindTexture(GL_TEXTURE_2D, 0);
}

OpenGLTexture2D::~OpenGLTexture2D()
{
    if (m_RendererID)
        glDeleteTextures(1, &m_RendererID);
}

void OpenGLTexture2D::SetData(void* data, uint32_t)
{
    if (!data)
        return;

    glBindTexture(GL_TEXTURE_2D, m_RendererID);

    GLint alignment = 4;
    glGetIntegerv(GL_UNPACK_ALIGNMENT, &alignment);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexSubImage2D(
        GL_TEXTURE_2D,
        0,
        0,
        0,
        static_cast<GLsizei>(m_Descriptor.Width),
        static_cast<GLsizei>(m_Descriptor.Height),
        m_DataFormat,
        m_Descriptor.Format == ImageFormat::RGBA32F ? GL_FLOAT : GL_UNSIGNED_BYTE,
        data);
    glPixelStorei(GL_UNPACK_ALIGNMENT, alignment);

    if (m_Descriptor.GenerateMips)
        glGenerateMipmap(GL_TEXTURE_2D);

    glBindTexture(GL_TEXTURE_2D, 0);
}

void OpenGLTexture2D::SetData(Buffer& buffer)
{
    if (buffer.Empty())
        return;

    SetData(buffer.Data(), static_cast<uint32_t>(buffer.Size()));
}

void OpenGLTexture2D::SetAnisotropy(int level)
{
#if !defined(BOON_PLATFORM_WEB) && !defined(BOON_PLATFORM_ANDROID)
    if (!m_Descriptor.GenerateMips || m_Anisotropy == level) return;
    static const float maximum = [] {
        bool supported = GLAD_GL_VERSION_4_6 != 0;
        GLint count = 0;
        glGetIntegerv(GL_NUM_EXTENSIONS, &count);
        for (GLint i = 0; i < count && !supported; ++i)
        {
            auto* ext = reinterpret_cast<const char*>(glGetStringi(GL_EXTENSIONS,i));
            supported = !std::strcmp(ext,"GL_EXT_texture_filter_anisotropic") ||
                        !std::strcmp(ext,"GL_ARB_texture_filter_anisotropic");
        }
        float limit = 1.f;
        if (supported) glGetFloatv(GL_MAX_TEXTURE_MAX_ANISOTROPY, &limit);
        return limit;
    }();
    if (maximum > 1.f)
        glTextureParameterf(m_RendererID, GL_TEXTURE_MAX_ANISOTROPY, std::min(maximum, float(std::clamp(level,1,16))));
    m_Anisotropy = level;
#endif
}

void OpenGLTexture2D::Bind(uint32_t slot) const
{
#if defined(BOON_PLATFORM_WEB) || defined(BOON_PLATFORM_ANDROID)
    glActiveTexture(GL_TEXTURE0 + slot);
    glBindTexture(GL_TEXTURE_2D, m_RendererID);
#else
    glBindTextureUnit(slot, m_RendererID);
#endif
}