#include "OpenGLUniformBuffer.h"

#include "BoonDebug/Logger.h"
#include "Platform/OpenGL/Common/OpenGLHeaders.h"

using namespace Boon;

OpenGLUniformBuffer::OpenGLUniformBuffer(size_t size, uint32_t binding)
    : m_Size(size)
    , m_Binding(binding)
{
    glGenBuffers(1, &m_ID);

    glBindBuffer(GL_UNIFORM_BUFFER, m_ID);

    glBufferData(
        GL_UNIFORM_BUFFER,
        static_cast<GLsizeiptr>(m_Size),
        nullptr,
        GL_DYNAMIC_DRAW);

    glBindBufferBase(
        GL_UNIFORM_BUFFER,
        m_Binding,
        m_ID);

    glBindBuffer(GL_UNIFORM_BUFFER, 0);
}

OpenGLUniformBuffer::~OpenGLUniformBuffer()
{
    if (m_ID)
        glDeleteBuffers(1, &m_ID);
}

void OpenGLUniformBuffer::Bind() const
{
    glBindBufferBase(GL_UNIFORM_BUFFER, m_Binding, m_ID);
}

void OpenGLUniformBuffer::SetData(const void* data, size_t size, uint32_t offset)
{
    if (!data || size == 0)
        return;

    if (offset + size > m_Size)
    {
        BOON_LOG_ERROR("UniformBuffer SetData out of bounds. Offset: {}, Size: {}, BufferSize: {}", offset, size,m_Size);

        return;
    }

    glBindBuffer(GL_UNIFORM_BUFFER, m_ID);

    Bind();
    glBufferSubData(GL_UNIFORM_BUFFER, static_cast<GLintptr>(offset), static_cast<GLsizeiptr>(size), data);

    glBindBuffer(GL_UNIFORM_BUFFER, 0);
}
