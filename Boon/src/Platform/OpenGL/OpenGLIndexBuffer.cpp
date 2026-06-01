#include "OpenGLIndexBuffer.h"

#include "Platform/OpenGL/Common/OpenGLHeaders.h"

using namespace Boon;

OpenGLIndexBuffer::OpenGLIndexBuffer(uint32_t* indices, uint32_t count)
    : m_Count(count)
{
    Init(indices, count);
}

OpenGLIndexBuffer::~OpenGLIndexBuffer()
{
    if (m_ID)
        glDeleteBuffers(1, &m_ID);
}

void OpenGLIndexBuffer::Bind() const
{
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, m_ID);
}

void OpenGLIndexBuffer::Unbind() const
{
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
}

void OpenGLIndexBuffer::Init(uint32_t* indices, uint32_t count)
{
    glGenBuffers(1, &m_ID);

    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, m_ID);

    glBufferData(
        GL_ELEMENT_ARRAY_BUFFER,
        static_cast<GLsizeiptr>(count * sizeof(uint32_t)),
        indices,
        GL_STATIC_DRAW);
}