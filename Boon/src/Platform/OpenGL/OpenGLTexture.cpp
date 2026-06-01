#include "OpenGLTexture.h"

#include "Platform/OpenGL/Common/OpenGLHeaders.h"

using namespace Boon;

namespace Utils
{
    static GLenum ImageFormatToGLDataFormat(ImageFormat format)
    {
        switch (format)
        {
        case ImageFormat::RGB8:  return GL_RGB;
        case ImageFormat::RGBA8: return GL_RGBA;
        default:                 return GL_RGBA;
        }
    }

    static GLenum ImageFormatToGLInternalFormat(ImageFormat format)
    {
        switch (format)
        {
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
        GL_UNSIGNED_BYTE,
        nullptr);

    glTexParameteri(
        GL_TEXTURE_2D,
        GL_TEXTURE_MIN_FILTER,
        Utils::ImageFilterToGLFilter(descriptor.MinFilter, descriptor.GenerateMips));

    glTexParameteri(
        GL_TEXTURE_2D,
        GL_TEXTURE_MAG_FILTER,
        Utils::ImageFilterToGLFilter(descriptor.MagFilter));

    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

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

    glTexSubImage2D(
        GL_TEXTURE_2D,
        0,
        0,
        0,
        static_cast<GLsizei>(m_Descriptor.Width),
        static_cast<GLsizei>(m_Descriptor.Height),
        m_DataFormat,
        GL_UNSIGNED_BYTE,
        data);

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

void OpenGLTexture2D::Bind(uint32_t slot) const
{
#if defined(BOON_PLATFORM_WEB) || defined(BOON_PLATFORM_ANDROID)
    glActiveTexture(GL_TEXTURE0 + slot);
    glBindTexture(GL_TEXTURE_2D, m_RendererID);
#else
    glBindTextureUnit(slot, m_RendererID);
#endif
}