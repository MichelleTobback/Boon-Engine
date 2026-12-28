#include "Panels/ContentBrowser.h"
#include <Command/EditorCommandQueue.h>
#include <Core/EditorContext.h>
#include <Core/FileDialog.h>
#include <BoonDebug/Logger.h>
#include <algorithm>
#include <cstdio>

namespace BoonEditor
{
    void ContentBrowser::Request(Action action, AssetHandle id, fs::path folder)
    {
        auto& db = AssetDatabase::Get();
        m_Action = action;
        m_RequestAction = true;
        m_Inspected = id;
        m_IsFolder = !folder.empty();
        m_Target = m_IsFolder ? folder : db.GetPath(id);
        m_Feedback.clear();
        m_UsedBy.clear();
        if (action == Action::Rename)
        {
            std::snprintf(m_NewName,sizeof(m_NewName),"%s",m_Target.filename().string().c_str());
            return;
        }
        if (action == Action::Issues) m_Scanner.Scan();
        m_References.Rebuild(db);
        if (action != Action::Delete) return;

        auto targeted = [&](AssetHandle candidate) {
            if (!m_IsFolder) return candidate == id;
            auto path = db.GetSourcePath(candidate).lexically_relative(folder);
            return !path.empty() && *path.begin() != "..";
        };
        db.ForEachEntry([&](AssetHandle candidate, const std::string&) {
            if (!targeted(candidate)) return;
            if (db.GetPath(candidate) == db.GetStartupScene()) m_UsedBy.emplace_back("Project startup scene");
            for (auto user : m_References.Users(candidate))
                if (!targeted(user)) m_UsedBy.push_back(db.GetPath(user).generic_string());
        });
        std::sort(m_UsedBy.begin(),m_UsedBy.end());
        m_UsedBy.erase(std::unique(m_UsedBy.begin(),m_UsedBy.end()),m_UsedBy.end());
    }

    void ContentBrowser::QueueImport(fs::path key, fs::path replacement)
    {
        GetContext().GetCommandQueue()->Push<ActionCommand>([this,key,replacement] {
            auto& db = AssetDatabase::Get();
            const bool ok = replacement.empty() ? m_Scanner.Reimport(key) : m_Scanner.Restore(key,replacement);
            m_Feedback = (ok ? "Imported " : "Import failed for ") + key.generic_string();
            if (ok) { BOON_LOG("{}",m_Feedback); }
            else { BOON_LOG_ERROR("{}. Open the asset audit for details.",m_Feedback); }
            m_References.Rebuild(db);
        });
    }

    void ContentBrowser::DrawActions()
    {
        auto& db = AssetDatabase::Get();
        constexpr auto title = "Manage assets";
        if (m_RequestAction)
        {
            ImGui::OpenPopup(title);
            m_RequestAction = false;
        }
        ImGui::SetNextWindowSize({std::min(570.f,ImGui::GetIO().DisplaySize.x*.9f),
            std::min(435.f,ImGui::GetIO().DisplaySize.y*.84f)}, ImGuiCond_Appearing);
        if (!ImGui::BeginPopupModal(title,nullptr,ImGuiWindowFlags_NoSavedSettings)) return;
        const auto label = [&](AssetHandle id) {
            if (db.Exists(id)) return db.GetPath(id).generic_string();
            if (auto* meta = db.GetLibrary().GetMeta(id)) return meta->sourcePath.generic_string();
            return std::string("Unresolved UUID ") + std::to_string(id);
        };
        auto links = [&](const char* heading, const std::vector<AssetHandle>& handles) {
            ImGui::PushID(heading);
            ImGui::SeparatorText(heading);
            if (handles.empty()) ImGui::TextDisabled("None");
            for (auto id : handles)
            {
                ImGui::PushID(std::to_string(id).c_str());
                if (ImGui::Selectable(label(id).c_str(),false,ImGuiSelectableFlags_DontClosePopups))
                {
                    m_Inspected = id;
                    m_Action = Action::Inspect;
                    m_Feedback.clear();
                }
                ImGui::PopID();
            }
            ImGui::PopID();
        };
        ImGui::BeginChild("##details",{0,-ImGui::GetFrameHeightWithSpacing()*2.2f});
        if (m_Action == Action::Inspect)
        {
            const auto id = m_Inspected;
            ImGui::TextWrapped("%s",label(id).c_str());
            ImGui::TextDisabled("UUID %llu",static_cast<unsigned long long>(id));
            ImGui::SameLine();
            if (ImGui::SmallButton("Copy UUID")) ImGui::SetClipboardText(std::to_string(id).c_str());
            if (const auto* meta = db.GetLibrary().GetMeta(id))
                ImGui::TextWrapped("Cooked file   %s",meta->runtimePath.generic_string().c_str());
            if (db.Exists(id) && db.GetSourcePath(id) == m_root / db.GetPath(id))
            {
                if (ImGui::Button("Reimport")) QueueImport(db.GetPath(id));
                ImGui::SameLine();
            }
            if (ImGui::Button("Project audit")) { m_Action = Action::Issues; m_Feedback.clear(); }
            links("Dependencies",m_References.Dependencies(id));
            links("Used by",m_References.Users(id));
            ImGui::TextDisabled("Saved assets and scenes only");
        }
        else if (m_Action == Action::Issues)
        {
            ImGui::SeparatorText("Project sources");
            using Status = AssetDirectoryScanner::Status;
            if (m_Scanner.Issues().empty()) ImGui::TextDisabled("All known project sources are up to date");
            size_t changed = 0;
            for (const auto& [key,issue] : m_Scanner.Issues())
            {
                ImGui::PushID(key.c_str());
                ImGui::TextWrapped("%s",key.c_str());
                ImGui::TextWrapped("%s",issue.message.c_str());
                if (issue.status == Status::MissingSource)
                {
                    if (ImGui::Button("Restore from file..."))
                    {
                        FileDialog::Options options;
                        options.title = L"Copy replacement to the missing source path";
                        options.filters = {{L"Matching source",L"*" + fs::path(key).extension().wstring()}};
                        auto result = FileDialog::OpenFileBlocking(options);
                        if (result.Succeeded()) QueueImport(key,result.FirstPath());
                    }
                }
                else
                {
                    if (issue.status == Status::Changed) ++changed;
                    if (ImGui::Button(issue.status == Status::MissingMeta ? "Restore UUID and reimport" : "Reimport"))
                        QueueImport(key);
                }
                if (issue.id.IsValid())
                {
                    ImGui::SameLine();
                    if (ImGui::Button("References")) { m_Inspected = issue.id; m_Action = Action::Inspect; }
                }
                ImGui::Separator();
                ImGui::PopID();
            }
            if (changed > 1 && ImGui::Button("Reimport all changed sources"))
                for (const auto& [key,issue] : m_Scanner.Issues())
                    if (issue.status == Status::Changed) QueueImport(key);
            links("Missing references",m_References.Missing());
            for (const auto& error : m_References.Errors) ImGui::TextWrapped("%s",error.c_str());
        }
        else
        {
            ImGui::SeparatorText(m_Action == Action::Rename ? "Rename" : "Delete permanently");
            ImGui::TextWrapped("%s",m_Target.generic_string().c_str());
            if (m_Action == Action::Rename)
            {
                if (ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere();
                ImGui::SetNextItemWidth(-1);
                const bool enter = ImGui::InputText("##name",m_NewName,sizeof(m_NewName),
                    ImGuiInputTextFlags_AutoSelectAll | ImGuiInputTextFlags_EnterReturnsTrue);
                ImGui::TextWrapped("Keep the file extension. This changes files on disk and cannot be undone.");
                if (ImGui::Button("Rename") || enter)
                {
                    if (m_IsFolder) db.RenameFolder(m_Target,m_NewName);
                    else db.Rename(m_Inspected,m_NewName);
                    m_Feedback = db.LastError();
                    if (m_Feedback.empty()) m_Action = Action::None;
                }
            }
            else if (!m_UsedBy.empty() || !m_References.Errors.empty())
            {
                ImGui::TextWrapped("Deletion blocked. Resolve these references or audit errors first.");
                for (auto& path : m_UsedBy) ImGui::TextWrapped("%s",path.c_str());
                for (auto& error : m_References.Errors) ImGui::TextWrapped("%s",error.c_str());
            }
            else
            {
                ImGui::TextWrapped("This deletes the source, metadata and cooked assets. Folder deletion includes unregistered files. Check script paths and unsaved edits first. This cannot be undone.");
                if (ImGui::Button("Delete permanently"))
                {
                    if (m_pSelectedAsset) m_pSelectedAsset->Set(UUID::Null);
                    GetContext().GetCommandQueue()->Push<ActionCommand>([target=m_Target,folder=m_IsFolder,id=m_Inspected] {
                        if (folder) AssetDatabase::Get().RemoveRecursively(target);
                        else AssetDatabase::Get().Remove(id);
                    });
                    m_Action = Action::None;
                }
            }
        }
        ImGui::EndChild();
        ImGui::TextWrapped("%s",m_Feedback.c_str());
        if (ImGui::Button("Close") || ImGui::IsKeyPressed(ImGuiKey_Escape) || m_Action == Action::None)
            ImGui::CloseCurrentPopup();
        if (m_Action == Action::Inspect || m_Action == Action::Issues)
        {
            ImGui::SameLine();
            if (ImGui::Button("Rescan")) { m_Scanner.Scan(); m_References.Rebuild(db); }
        }
        ImGui::EndPopup();
    }
}
