#include "Command/EditorCommandQueue.h"

namespace BoonEditor
{
    void EditorCommandQueue::Execute()
    {
        while (!m_CommandQueue.empty())
        {
            auto cmd = std::move(m_CommandQueue.front());
            m_CommandQueue.pop();
            cmd->Execute();
            if (dynamic_cast<EditorCommand*>(cmd.get()))
            {
                m_Redo.clear();
                m_History.emplace_back(static_cast<EditorCommand*>(cmd.release()));
            }
        }
    }

    void EditorCommandQueue::RequestUndo()
    {
        Execute();
        if (m_History.empty()) return;
        auto cmd = std::move(m_History.back());
        m_History.pop_back();
        cmd->Undo();
        m_Redo.push_back(std::move(cmd));
    }

    void EditorCommandQueue::RequestRedo()
    {
        Execute();
        if (m_Redo.empty()) return;
        auto cmd = std::move(m_Redo.back());
        m_Redo.pop_back();
        cmd->Execute();
        m_History.push_back(std::move(cmd));
    }

    void EditorCommandQueue::Clear()
    {
        m_CommandQueue = {};
        m_History.clear();
        m_Redo.clear();
    }
}
