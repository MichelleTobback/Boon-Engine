#include "Platform/OpenGL/Common/OpenGLCommandList.h"

#include "Platform/OpenGL/Common/OpenGLHeaders.h"
#include "Renderer/VertexInput.h"
#include "Renderer/IndexBuffer.h"

namespace Boon
{
    OpenGLCommandList::~OpenGLCommandList()
    {
#if !defined(BOON_PLATFORM_WEB) && !defined(BOON_PLATFORM_ANDROID)
        if (m_TimerQueries[0]) glDeleteQueries(4, m_TimerQueries);
#endif
    }
    void OpenGLCommandList::BeginFrame()
    {
    }

    void OpenGLCommandList::EndFrame()
    {
    }

    void OpenGLCommandList::SetViewport(const RHIViewport& viewport)
    {
        glViewport(
            static_cast<GLint>(viewport.X),
            static_cast<GLint>(viewport.Y),
            static_cast<GLsizei>(viewport.Width),
            static_cast<GLsizei>(viewport.Height));
    }

    void OpenGLCommandList::SetClearColor(const glm::vec4& color)
    {
        glClearColor(color.r, color.g, color.b, color.a);
    }

    void OpenGLCommandList::Clear()
    {
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    }

    void OpenGLCommandList::DrawIndexed(const std::shared_ptr<VertexInput>& vertexInput, uint32_t indexCount, uint32_t firstIndex, uint32_t instanceCount)
    {
        if (!instanceCount || !vertexInput || !vertexInput->GetIndexBuffer())
            return;

        const uint32_t count =
            indexCount ? indexCount : vertexInput->GetIndexBuffer()->GetCount();

        if (count == 0 || firstIndex >= vertexInput->GetIndexBuffer()->GetCount() ||
            count > vertexInput->GetIndexBuffer()->GetCount() - firstIndex)
            return;

        vertexInput->Bind();

        const void* offset = reinterpret_cast<const void*>(static_cast<uintptr_t>(firstIndex) * sizeof(uint32_t));
        if (instanceCount > 1) glDrawElementsInstanced(GL_TRIANGLES, static_cast<GLsizei>(count), GL_UNSIGNED_INT, offset, instanceCount);
        else glDrawElements(GL_TRIANGLES, static_cast<GLsizei>(count), GL_UNSIGNED_INT, offset);
    }

    float OpenGLCommandList::BeginGpuTimer()
    {
#if defined(BOON_PLATFORM_WEB) || defined(BOON_PLATFORM_ANDROID)
        return 0.f;
#else
        if (!m_TimerQueries[0]) glGenQueries(4, m_TimerQueries);
        float last = 0.f;
        while (m_TimerIssued)
        {
            GLuint available = 0;
            glGetQueryObjectuiv(m_TimerQueries[m_TimerRead], GL_QUERY_RESULT_AVAILABLE, &available);
            if (!available) break;
            GLuint64 ns = 0;
            glGetQueryObjectui64v(m_TimerQueries[m_TimerRead], GL_QUERY_RESULT, &ns);
            last = float(ns) / 1000000.f;
            m_TimerRead = (m_TimerRead + 1) % 4;
            --m_TimerIssued;
        }
        if (!m_Active && m_TimerIssued < 4)
        {
            glBeginQuery(GL_TIME_ELAPSED, m_TimerQueries[m_TimerWrite]);
            m_Active = true;
        }
        return last;
#endif
    }

    void OpenGLCommandList::EndGpuTimer()
    {
#if !defined(BOON_PLATFORM_WEB) && !defined(BOON_PLATFORM_ANDROID)
        if (!m_Active) return;
        glEndQuery(GL_TIME_ELAPSED);
        m_Active = false;
        m_TimerWrite = (m_TimerWrite + 1) % 4;
        ++m_TimerIssued;
#endif
    }

    void OpenGLCommandList::DrawArrays(const std::shared_ptr<VertexInput>& vertexInput, uint32_t vertexCount)
    {
        if (!vertexInput || vertexCount == 0)
            return;

        vertexInput->Bind();

        glDrawArrays(GL_TRIANGLES, 0, static_cast<GLsizei>(vertexCount));
    }

    void OpenGLCommandList::DrawLines(const std::shared_ptr<VertexInput>& vertexInput, uint32_t lineCount)
    {
        if (!vertexInput)
            return;

        vertexInput->Bind();

        const uint32_t count = lineCount ? lineCount * 2 :
            vertexInput->GetIndexBuffer() ? vertexInput->GetIndexBuffer()->GetCount() : 0;

        if (count == 0)
            return;

#if !defined(BOON_PLATFORM_WEB)
        glLineWidth(2.0f);
#endif

        glDrawArrays(GL_LINES, 0, static_cast<GLsizei>(count));
    }
}
