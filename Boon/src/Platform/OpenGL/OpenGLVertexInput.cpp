#include "OpenGLVertexInput.h"

#include "Platform/OpenGL/Common/OpenGLHeaders.h"

using namespace Boon;

static GLenum ShaderDataTypeToOpenGLBaseType(ShaderDataType type)
{
    switch (type)
    {
    case ShaderDataType::Float:  return GL_FLOAT;
    case ShaderDataType::Float2: return GL_FLOAT;
    case ShaderDataType::Float3: return GL_FLOAT;
    case ShaderDataType::Float4: return GL_FLOAT;
    case ShaderDataType::Mat3:   return GL_FLOAT;
    case ShaderDataType::Mat4:   return GL_FLOAT;

    case ShaderDataType::Int:    return GL_INT;
    case ShaderDataType::Int2:   return GL_INT;
    case ShaderDataType::Int3:   return GL_INT;
    case ShaderDataType::Int4:   return GL_INT;

    case ShaderDataType::Bool:   return GL_BOOL;

    default:                     return 0;
    }
}

OpenGLVertexInput::OpenGLVertexInput()
{
    glGenVertexArrays(1, &m_ID);
}

OpenGLVertexInput::~OpenGLVertexInput()
{
    if (m_ID)
        glDeleteVertexArrays(1, &m_ID);
}

void OpenGLVertexInput::Bind() const
{
    glBindVertexArray(m_ID);
}

void OpenGLVertexInput::Unbind() const
{
    glBindVertexArray(0);
}

void OpenGLVertexInput::AddVertexBuffer(const std::shared_ptr<VertexBuffer>& pVertexBuffer)
{
    if (!pVertexBuffer)
        return;

    glBindVertexArray(m_ID);
    pVertexBuffer->Bind();

    const auto& layout = pVertexBuffer->GetLayout();

    for (const auto& element : layout)
    {
        switch (element.Type)
        {
        case ShaderDataType::Float:
        case ShaderDataType::Float2:
        case ShaderDataType::Float3:
        case ShaderDataType::Float4:
        {
            glEnableVertexAttribArray(m_VertexBufferIndex);

            glVertexAttribPointer(
                m_VertexBufferIndex,
                static_cast<GLint>(element.GetComponentCount()),
                ShaderDataTypeToOpenGLBaseType(element.Type),
                element.Normalized ? GL_TRUE : GL_FALSE,
                static_cast<GLsizei>(layout.GetStride()),
                reinterpret_cast<const void*>(static_cast<uintptr_t>(element.Offset)));

            m_VertexBufferIndex++;
            break;
        }

        case ShaderDataType::Int:
        case ShaderDataType::Int2:
        case ShaderDataType::Int3:
        case ShaderDataType::Int4:
        case ShaderDataType::Bool:
        {
            glEnableVertexAttribArray(m_VertexBufferIndex);

            glVertexAttribIPointer(
                m_VertexBufferIndex,
                static_cast<GLint>(element.GetComponentCount()),
                ShaderDataTypeToOpenGLBaseType(element.Type),
                static_cast<GLsizei>(layout.GetStride()),
                reinterpret_cast<const void*>(static_cast<uintptr_t>(element.Offset)));

            m_VertexBufferIndex++;
            break;
        }

        case ShaderDataType::Mat3:
        case ShaderDataType::Mat4:
        {
            const uint8_t count = element.GetComponentCount();

            for (uint8_t i = 0; i < count; i++)
            {
                glEnableVertexAttribArray(m_VertexBufferIndex);

                glVertexAttribPointer(
                    m_VertexBufferIndex,
                    count,
                    ShaderDataTypeToOpenGLBaseType(element.Type),
                    element.Normalized ? GL_TRUE : GL_FALSE,
                    static_cast<GLsizei>(layout.GetStride()),
                    reinterpret_cast<const void*>(
                        static_cast<uintptr_t>(element.Offset + sizeof(float) * count * i)));

#if !defined(BOON_PLATFORM_WEB)
                glVertexAttribDivisor(m_VertexBufferIndex, 1);
#else
                glVertexAttribDivisor(m_VertexBufferIndex, 1);
#endif

                m_VertexBufferIndex++;
            }

            break;
        }

        default:
            break;
        }
    }

    m_pVertexBuffers.push_back(pVertexBuffer);
}

void OpenGLVertexInput::SetIndexBuffer(const std::shared_ptr<IndexBuffer>& pIndexBuffer)
{
    if (!pIndexBuffer)
        return;

    glBindVertexArray(m_ID);
    pIndexBuffer->Bind();

    m_pIndexBuffer = pIndexBuffer;
}