#include "OpenGLVertexBuffer.h"

#include "Platform/OpenGL/Common/OpenGLHeaders.h"

using namespace Boon;

OpenGLVertexBuffer::OpenGLVertexBuffer(float* vertices, uint32_t size)
{
    Init(vertices, size);
}

OpenGLVertexBuffer::OpenGLVertexBuffer(uint32_t size)
{
    Init(nullptr, size);
}

OpenGLVertexBuffer::~OpenGLVertexBuffer()
{
    if (m_ID)
        glDeleteBuffers(1, &m_ID);
}

void OpenGLVertexBuffer::Bind() const
{
    glBindBuffer(GL_ARRAY_BUFFER, m_ID);
}

void OpenGLVertexBuffer::Unbind() const
{
    glBindBuffer(GL_ARRAY_BUFFER, 0);
}

void OpenGLVertexBuffer::SetData(const void* data, uint32_t size)
{
    if (!data || size == 0)
        return;

    glBindBuffer(GL_ARRAY_BUFFER, m_ID);
    glBufferSubData(
        GL_ARRAY_BUFFER,
        0,
        static_cast<GLsizeiptr>(size),
        data);
}

void OpenGLVertexBuffer::Init(float* vertices, uint32_t size)
{
    glGenBuffers(1, &m_ID);
    glBindBuffer(GL_ARRAY_BUFFER, m_ID);

    glBufferData(
        GL_ARRAY_BUFFER,
        static_cast<GLsizeiptr>(size),
        vertices,
        vertices ? GL_STATIC_DRAW : GL_DYNAMIC_DRAW);
}