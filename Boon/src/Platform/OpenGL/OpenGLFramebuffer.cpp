#include "OpenGLFramebuffer.h"

#include "Platform/OpenGL/Common/OpenGLHeaders.h"
#include <BoonDebug/Logger.h>

#include <algorithm>
#include <array>

using namespace Boon;

static constexpr uint32_t s_MaxFramebufferSize = 8192;
#if defined(BOON_PLATFORM_WEB) || defined(BOON_PLATFORM_ANDROID)
static constexpr size_t s_MaxDrawBuffers = 4;
#else
static constexpr size_t s_MaxDrawBuffers = 5;
#endif

namespace Utils
{
    static bool IsDepthFormat(FramebufferTextureFormat format)
    {
        return format == FramebufferTextureFormat::DEPTH24STENCIL8;
    }

    static GLenum TextureTarget(bool multisampled)
    {
#if defined(BOON_PLATFORM_WEB)
        return GL_TEXTURE_2D;
#else
        return multisampled ? GL_TEXTURE_2D_MULTISAMPLE : GL_TEXTURE_2D;
#endif
    }

    static void CreateTexture(uint32_t* outID)
    {
        glGenTextures(1, outID);
    }

    static void BindTexture(bool multisampled, uint32_t id)
    {
        glBindTexture(TextureTarget(multisampled), id);
    }

    static void SetDefaultTextureParameters()
    {
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

#if !defined(BOON_PLATFORM_WEB)
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_R, GL_CLAMP_TO_EDGE);
#endif
    }

    static void AttachColorTexture(
        uint32_t id,
        int samples,
        GLenum internalFormat,
        GLenum format,
        GLenum type,
        uint32_t width,
        uint32_t height,
        int index)
    {
        const bool multisampled = samples > 1;

        BindTexture(multisampled, id);

#if !defined(BOON_PLATFORM_WEB)
        if (multisampled)
        {
            glTexImage2DMultisample(
                GL_TEXTURE_2D_MULTISAMPLE,
                samples,
                internalFormat,
                static_cast<GLsizei>(width),
                static_cast<GLsizei>(height),
                GL_FALSE);
        }
        else
#endif
        {
            glTexImage2D(
                GL_TEXTURE_2D,
                0,
                static_cast<GLint>(internalFormat),
                static_cast<GLsizei>(width),
                static_cast<GLsizei>(height),
                0,
                format,
                type,
                nullptr);

            SetDefaultTextureParameters();
        }

        glFramebufferTexture2D(
            GL_FRAMEBUFFER,
            GL_COLOR_ATTACHMENT0 + index,
            TextureTarget(multisampled),
            id,
            0);
    }

    static void AttachDepthTexture(
        uint32_t id,
        int samples,
        GLenum internalFormat,
        GLenum attachmentType,
        uint32_t width,
        uint32_t height)
    {
        const bool multisampled = samples > 1;

        BindTexture(multisampled, id);

#if !defined(BOON_PLATFORM_WEB)
        if (multisampled)
        {
            glTexImage2DMultisample(
                GL_TEXTURE_2D_MULTISAMPLE,
                samples,
                internalFormat,
                static_cast<GLsizei>(width),
                static_cast<GLsizei>(height),
                GL_FALSE);
        }
        else
#endif
        {
            glTexImage2D(
                GL_TEXTURE_2D,
                0,
                static_cast<GLint>(internalFormat),
                static_cast<GLsizei>(width),
                static_cast<GLsizei>(height),
                0,
                GL_DEPTH_STENCIL,
                GL_UNSIGNED_INT_24_8,
                nullptr);

            SetDefaultTextureParameters();
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_MODE, GL_NONE);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        }

        glFramebufferTexture2D(
            GL_FRAMEBUFFER,
            attachmentType,
            TextureTarget(multisampled),
            id,
            0);
    }

    static GLenum ColorFormatInternal(FramebufferTextureFormat format)
    {
        switch (format)
        {
        case FramebufferTextureFormat::RGBA8:       return GL_RGBA8;
        case FramebufferTextureFormat::RGBA16F:     return GL_RGBA16F;
        case FramebufferTextureFormat::RED_INTEGER: return GL_R32I;
        default:                                    return GL_NONE;
        }
    }

    static GLenum ColorFormatExternal(FramebufferTextureFormat format)
    {
        switch (format)
        {
        case FramebufferTextureFormat::RGBA8:       return GL_RGBA;
        case FramebufferTextureFormat::RGBA16F:     return GL_RGBA;
        case FramebufferTextureFormat::RED_INTEGER: return GL_RED_INTEGER;
        default:                                    return GL_NONE;
        }
    }

    static GLenum ColorFormatType(FramebufferTextureFormat format)
    {
        switch (format)
        {
        case FramebufferTextureFormat::RGBA8:       return GL_UNSIGNED_BYTE;
        case FramebufferTextureFormat::RGBA16F:     return GL_FLOAT;
        case FramebufferTextureFormat::RED_INTEGER: return GL_INT;
        default:                                    return GL_UNSIGNED_BYTE;
        }
    }
}

OpenGLFramebuffer::OpenGLFramebuffer(const FramebufferDescriptor& desc)
    : m_Desc(desc)
{
    for (const auto& spec : m_Desc.Attachments.Attachments)
    {
#if defined(BOON_PLATFORM_WEB)
        if (spec.TextureFormat == FramebufferTextureFormat::RED_INTEGER)
        {
            BOON_LOG_WARN("Skipping RED_INTEGER framebuffer attachment on web.");
            continue;
        }
#endif

        if (Utils::IsDepthFormat(spec.TextureFormat))
            m_DepthAttachmentDescriptor = spec;
        else
            m_ColorAttachmentDescriptors.emplace_back(spec);
    }

    Invalidate();
}

OpenGLFramebuffer::~OpenGLFramebuffer()
{
    if (m_ID)
        glDeleteFramebuffers(1, &m_ID);

    if (!m_ColorAttachments.empty())
        glDeleteTextures(static_cast<GLsizei>(m_ColorAttachments.size()), m_ColorAttachments.data());

    if (m_DepthAttachment)
        glDeleteTextures(1, &m_DepthAttachment);
}

void OpenGLFramebuffer::Invalidate()
{
    if (m_ID)
    {
        glDeleteFramebuffers(1, &m_ID);
        m_ID = 0;
    }

    if (!m_ColorAttachments.empty())
    {
        glDeleteTextures(static_cast<GLsizei>(m_ColorAttachments.size()), m_ColorAttachments.data());
        m_ColorAttachments.clear();
    }

    if (m_DepthAttachment)
    {
        glDeleteTextures(1, &m_DepthAttachment);
        m_DepthAttachment = 0;
    }

#if defined(BOON_PLATFORM_WEB)
    m_Desc.Samples = 1;
#endif

    glGenFramebuffers(1, &m_ID);
    glBindFramebuffer(GL_FRAMEBUFFER, m_ID);

    const bool multisample = m_Desc.Samples > 1;

    if (!m_ColorAttachmentDescriptors.empty())
    {
        m_ColorAttachments.resize(m_ColorAttachmentDescriptors.size());

        for (size_t i = 0; i < m_ColorAttachments.size(); ++i)
        {
            Utils::CreateTexture(&m_ColorAttachments[i]);

            const auto format = m_ColorAttachmentDescriptors[i].TextureFormat;

            Utils::AttachColorTexture(
                m_ColorAttachments[i],
                static_cast<int>(m_Desc.Samples),
                Utils::ColorFormatInternal(format),
                Utils::ColorFormatExternal(format),
                Utils::ColorFormatType(format),
                m_Desc.Width,
                m_Desc.Height,
                static_cast<int>(i));
        }
    }

    if (m_DepthAttachmentDescriptor.TextureFormat != FramebufferTextureFormat::None)
    {
        Utils::CreateTexture(&m_DepthAttachment);

        switch (m_DepthAttachmentDescriptor.TextureFormat)
        {
        case FramebufferTextureFormat::DEPTH24STENCIL8:
            Utils::AttachDepthTexture(
                m_DepthAttachment,
                static_cast<int>(m_Desc.Samples),
                GL_DEPTH24_STENCIL8,
                GL_DEPTH_STENCIL_ATTACHMENT,
                m_Desc.Width,
                m_Desc.Height);
            break;

        default:
            break;
        }
    }

    if (m_ColorAttachments.size() > 1)
    {
        std::array<GLenum, s_MaxDrawBuffers> buffers{};
        const size_t count = std::min(m_ColorAttachments.size(), buffers.size());
        for (size_t i = 0; i < count; ++i) buffers[i] = GL_COLOR_ATTACHMENT0 + GLenum(i);
        glDrawBuffers(static_cast<GLsizei>(count), buffers.data());
    }
    else if (m_ColorAttachments.empty())
    {
#if !defined(BOON_PLATFORM_WEB)
        glDrawBuffer(GL_NONE);
        glReadBuffer(GL_NONE);
#endif
    }

    GLenum status = glCheckFramebufferStatus(GL_FRAMEBUFFER);

    if (status != GL_FRAMEBUFFER_COMPLETE)
    {
        BOON_LOG_ERROR("Framebuffer incomplete: {}", status);
    }

    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

void OpenGLFramebuffer::Bind()
{
    glBindFramebuffer(GL_FRAMEBUFFER, m_ID);
    glViewport(0, 0, static_cast<GLsizei>(m_Desc.Width), static_cast<GLsizei>(m_Desc.Height));
}

void OpenGLFramebuffer::Unbind()
{
    if (m_Desc.SwapChainTarget)
    {
        glBindFramebuffer(GL_READ_FRAMEBUFFER, m_ID);
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, 0);

        glReadBuffer(GL_COLOR_ATTACHMENT0);

        glBlitFramebuffer(
            0,
            0,
            static_cast<GLint>(m_Desc.Width),
            static_cast<GLint>(m_Desc.Height),
            0,
            0,
            static_cast<GLint>(m_Desc.Width),
            static_cast<GLint>(m_Desc.Height),
            GL_COLOR_BUFFER_BIT,
            GL_NEAREST);
    }

    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

void OpenGLFramebuffer::Resize(uint32_t width, uint32_t height)
{
    if (width == 0 || height == 0)
        return;

    m_Desc.Width = std::min(width, s_MaxFramebufferSize);
    m_Desc.Height = std::min(height, s_MaxFramebufferSize);

    Invalidate();
}

int OpenGLFramebuffer::ReadPixel(uint32_t attachmentIndex, int x, int y)
{
#if defined(BOON_PLATFORM_WEB)
    return -1;
#else
    if (attachmentIndex >= m_ColorAttachments.size())
        return 0;

    glBindFramebuffer(GL_READ_FRAMEBUFFER, m_ID);
    glReadBuffer(GL_COLOR_ATTACHMENT0 + attachmentIndex);

    int pixelData = 0;
    glReadPixels(x, y, 1, 1, GL_RED_INTEGER, GL_INT, &pixelData);

    glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);

    return pixelData;
#endif
}

void OpenGLFramebuffer::ClearAttachment(uint32_t attachmentIndex, int value)
{
#if defined(BOON_PLATFORM_WEB)
    if (attachmentIndex >= m_ColorAttachmentDescriptors.size())
        return;

    if (m_ColorAttachmentDescriptors[attachmentIndex].TextureFormat == FramebufferTextureFormat::RED_INTEGER)
        return;
#endif

    if (attachmentIndex >= m_ColorAttachments.size())
        return;

    glBindFramebuffer(GL_FRAMEBUFFER, m_ID);

    const auto format = m_ColorAttachmentDescriptors[attachmentIndex].TextureFormat;

    if (format == FramebufferTextureFormat::RED_INTEGER)
    {
        const GLint clearValue[4] = { value, 0, 0, 0 };

        glClearBufferiv(GL_COLOR, static_cast<GLint>(attachmentIndex), clearValue);

        return;
    }

    const GLfloat clearValue[4] = { static_cast<float>(value), 0.0f, 0.0f, 1.0f };

    glClearBufferfv(GL_COLOR, static_cast<GLint>(attachmentIndex), clearValue);
}

void Boon::OpenGLFramebuffer::ClearDepthAttachment()
{
    // Clears respect the write mask left by the last pass (e.g. Canvas2D).
    glDepthMask(GL_TRUE);
    glClear(GL_DEPTH_BUFFER_BIT);
}

void OpenGLFramebuffer::ClearColorAttachment(uint32_t attachmentIndex, const glm::vec4& color)
{
    if (attachmentIndex >= m_ColorAttachments.size())
        return;

    const auto format = m_ColorAttachmentDescriptors[attachmentIndex].TextureFormat;
    if (format == FramebufferTextureFormat::RED_INTEGER)
        return;

    glBindFramebuffer(GL_FRAMEBUFFER, m_ID);

    const GLfloat clearValue[4] =
    {
        color.r,
        color.g,
        color.b,
        color.a
    };

    glClearBufferfv(GL_COLOR, static_cast<GLint>(attachmentIndex), clearValue);
}

bool OpenGLFramebuffer::BindColor(uint32_t index, uint32_t slot) const
{
    if (m_Desc.Samples != 1 || index >= m_ColorAttachments.size()) return false;
    GLint draw = 0, active = 0;
    glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &draw);
    if (GLuint(draw) == m_ID) return false;
    glGetIntegerv(GL_ACTIVE_TEXTURE, &active);
    glActiveTexture(GL_TEXTURE0 + slot);
    glBindTexture(GL_TEXTURE_2D, m_ColorAttachments[index]);
    glActiveTexture(active);
    return true;
}

bool OpenGLFramebuffer::BindDepth(uint32_t slot) const
{
    if (m_Desc.Samples != 1 || !m_DepthAttachment)
        return false;
    GLint active = 0;
    glGetIntegerv(GL_ACTIVE_TEXTURE, &active);
    glActiveTexture(GL_TEXTURE0 + slot);
    glBindTexture(GL_TEXTURE_2D, m_DepthAttachment);
    glActiveTexture(active);
    return true;
}

glm::ivec4 OpenGLFramebuffer::PresentPixels(int w, int h) const
{
    if (w <= 0 || h <= 0 || m_ColorAttachments.empty() || m_Desc.Samples != 1) return {};
    int sw = int(m_Desc.Width), sh = int(m_Desc.Height);
    if (!sw || !sh) return {};
    int scale = std::min(w / sw, h / sh);
    float fit = scale ? float(scale) : std::min(float(w) / sw, float(h) / sh);
    int dw = int(sw * fit), dh = int(sh * fit), x = (w - dw) / 2, y = (h - dh) / 2;
    GLint draw, read;
    glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &read);
    glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &draw);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, m_ID);
    glReadBuffer(GL_COLOR_ATTACHMENT0);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, 0);
    const GLfloat black[4] = {0,0,0,1};
    glClearBufferfv(GL_COLOR, 0, black);
    glBlitFramebuffer(0,0,sw,sh,x,y,x+dw,y+dh,GL_COLOR_BUFFER_BIT,GL_NEAREST);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, read);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, draw);
    return {x,y,dw,dh};
}

bool OpenGLFramebuffer::CopyPixelsTo(Framebuffer& destination, uint32_t index) const
{
    auto* dst = dynamic_cast<OpenGLFramebuffer*>(&destination);
    if (!dst || dst == this || dst->m_ColorAttachments.size() > s_MaxDrawBuffers || m_Desc.Samples != 1 || dst->m_Desc.Samples != 1 ||
        index >= m_ColorAttachments.size() || index >= dst->m_ColorAttachments.size() ||
        m_ColorAttachmentDescriptors[index].TextureFormat != dst->m_ColorAttachmentDescriptors[index].TextureFormat)
        return false;
    int w = dst->m_Desc.Width, h = dst->m_Desc.Height, sw = m_Desc.Width, sh = m_Desc.Height;
    if (!w || !h || !sw || !sh) return false;
    int scale = std::min(w / sw, h / sh);
    float fit = scale ? float(scale) : std::min(float(w) / sw, float(h) / sh);
    int dw = int(sw * fit), dh = int(sh * fit), x = (w - dw) / 2, y = (h - dh) / 2;
    GLint read, draw, previous;
    glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING,&read);
    glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING,&draw);
    glBindFramebuffer(GL_READ_FRAMEBUFFER,m_ID);
    glGetIntegerv(GL_READ_BUFFER,&previous);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER,dst->m_ID);
    glReadBuffer(GL_COLOR_ATTACHMENT0 + index);
    glDrawBuffer(GL_COLOR_ATTACHMENT0 + index);
    glBlitFramebuffer(0,0,sw,sh,x,y,x+dw,y+dh,GL_COLOR_BUFFER_BIT,GL_NEAREST);
    glReadBuffer(previous);
    GLenum buffers[s_MaxDrawBuffers]{};
    for (size_t i = 0; i < dst->m_ColorAttachments.size(); ++i) buffers[i] = GL_COLOR_ATTACHMENT0 + GLenum(i);
    glDrawBuffers(GLsizei(dst->m_ColorAttachments.size()),buffers);
    glBindFramebuffer(GL_READ_FRAMEBUFFER,read);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER,draw);
    return true;
}

bool OpenGLFramebuffer::CopyDepthAndIDTo(Framebuffer& destination) const
{
    auto* dst = dynamic_cast<OpenGLFramebuffer*>(&destination);
    if (!dst || dst == this || m_Desc.Samples != 1 || dst->m_Desc.Samples != 1 ||
        m_Desc.Width != dst->m_Desc.Width || m_Desc.Height != dst->m_Desc.Height ||
        dst->m_ColorAttachments.size() > s_MaxDrawBuffers ||
        !m_DepthAttachment || !dst->m_DepthAttachment || m_ColorAttachments.size() < 2 || dst->m_ColorAttachments.size() < 2 ||
        m_ColorAttachmentDescriptors[1].TextureFormat != FramebufferTextureFormat::RED_INTEGER ||
        dst->m_ColorAttachmentDescriptors[1].TextureFormat != FramebufferTextureFormat::RED_INTEGER)
        return false;
    GLint readFbo, drawFbo, readBuffer;
    glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &readFbo);
    glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &drawFbo);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, m_ID);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, dst->m_ID);
    glGetIntegerv(GL_READ_BUFFER, &readBuffer);
    GLenum buffers[s_MaxDrawBuffers]{};
    for (size_t i = 0; i < dst->m_ColorAttachments.size(); ++i)
    {
        GLint value;
        glGetIntegerv(GL_DRAW_BUFFER0 + GLenum(i), &value);
        buffers[i] = GLenum(value);
    }
    glReadBuffer(GL_COLOR_ATTACHMENT1);
    glDrawBuffer(GL_COLOR_ATTACHMENT1);
    glBlitFramebuffer(0, 0, static_cast<GLint>(m_Desc.Width), static_cast<GLint>(m_Desc.Height),
        0, 0, static_cast<GLint>(dst->m_Desc.Width), static_cast<GLint>(dst->m_Desc.Height),
        GL_DEPTH_BUFFER_BIT | GL_COLOR_BUFFER_BIT, GL_NEAREST);
    glReadBuffer(static_cast<GLenum>(readBuffer));
    glDrawBuffers(GLsizei(dst->m_ColorAttachments.size()), buffers);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, readFbo);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, drawFbo);
    return true;
}
