#include "Platform/OpenGL/Common/OpenGLCommandList.h"

#include "Platform/OpenGL/Common/OpenGLHeaders.h"
#include "Renderer/VertexInput.h"
#include "Renderer/IndexBuffer.h"

namespace Boon
{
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

    void OpenGLCommandList::DrawIndexed(const std::shared_ptr<VertexInput>& vertexInput, uint32_t indexCount)
    {
        if (!vertexInput || !vertexInput->GetIndexBuffer())
            return;

        const uint32_t count =
            indexCount ? indexCount : vertexInput->GetIndexBuffer()->GetCount();

        if (count == 0)
            return;

        vertexInput->Bind();

        glDrawElements(GL_TRIANGLES, static_cast<GLsizei>(count), GL_UNSIGNED_INT, nullptr);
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