#include "Core/PrefabEditing.h"
#include "Core/EditorContext.h"
#include "Core/SceneEditing.h"
#include "Command/EditorCommandQueue.h"
#include "Assets/AssetDatabase.h"
#include <Scene/Prefab.h>
#include <Component/NameComponent.h>
#include <BoonDebug/Logger.h>
#include <imgui.h>
#include <fstream>

namespace BoonEditor
{
    namespace
    {
        void Publish(EditorContext& context, GameObject root)
        {
            if (!root.IsValid() || root.GetScene()->IsRunning() || SceneEditing::Locked(root)) return;
            const auto asset = Prefab::Source(root);
            auto& registry = ServiceLocator::Get<AssetImporterRegistry>();
            const auto assets = registry.GetAssetRoots().at(0).sourceRoot;
            fs::path path;
            if (asset.IsValid())
            {
                auto* meta = context.GetEngineContext().AssetLib->GetMeta(asset);
                if (!meta || meta->type != AssetType::Prefab) return;
                path = (assets / meta->sourcePath).lexically_normal();
                if (path.extension() != ".prefab" || !fs::exists(path) ||
                    fs::relative(path, assets).generic_string().starts_with("..") ||
                    registry.LoadMeta(path).uuid != asset) return;
            }
            else
            {
                auto name = root.GetComponent<NameComponent>().Name;
                for (auto& ch : name)
                    if (!std::isalnum(static_cast<unsigned char>(ch)) && ch != '-' && ch != '_') ch = '_';
                if (name.empty()) name = "Object";
                auto folder = assets / "Prefabs";
                fs::create_directories(folder);
                path = folder / (name + ".prefab");
                for (int i = 2; fs::exists(path) || fs::exists(path.string() + ".meta"); ++i)
                    path = folder / (name + "_" + std::to_string(i) + ".prefab");
            }
            const auto text = Prefab::Capture(root);
            if (text.empty()) return;
            const auto staging = path.string() + ".tmp";
            if (fs::exists(staging)) return;
            std::ofstream out(staging, std::ios::binary);
            out << text;
            out.close();
            if (!out) { fs::remove(staging); return; }
            const auto backup = path.string() + ".previous";
            if (asset.IsValid())
            {
                if (fs::exists(backup)) { fs::remove(staging); return; }
                fs::copy_file(path, backup);
            }
            fs::rename(staging, path);
            const auto meta = registry.ImportFromRoot(0, path);
            if (!meta.IsValid())
            {
                if (asset.IsValid()) fs::rename(backup, path);
                else fs::remove(path);
                BOON_LOG_ERROR("Could not import prefab {}", path.string());
                return;
            }
            if (asset.IsValid()) fs::remove(backup);
            AssetDatabase::Get().RegisterAsset(meta.sourcePath.generic_string(), meta.uuid, 0);
            if (!Prefab::Link(root, meta.uuid)) BOON_LOG_ERROR("Could not link prefab {}", path.string());
            else if (asset.IsValid()) Prefab::Refresh(*root.GetScene());
            // A published source can affect closed scenes. It is a save boundary.
            context.GetCommandQueue()->Clear();
        }
    }

    void PrefabEditing::Menu(EditorContext& context, GameObjectContext* selection, GameObject root)
    {
        if (!root.IsValid() || root.GetScene()->IsRunning() || SceneEditing::Locked(root)) return;
        const auto asset = Prefab::Source(root);
        if (ImGui::MenuItem(asset.IsValid() ? "Apply to prefab" : "Create prefab"))
            context.GetCommandQueue()->Push<ActionCommand>([&context, root] {
                try { Publish(context, root); }
                catch (const std::exception& e) { BOON_LOG_ERROR("Prefab save failed: {}", e.what()); }
            });
        if (!asset.IsValid()) return;
        auto& scene = *root.GetScene();
        if (ImGui::MenuItem("Revert prefab"))
            SceneEditing::Edit(context, scene, selection, [root] { Prefab::Revert(root); });
        if (ImGui::MenuItem("Refresh all prefabs"))
            SceneEditing::Edit(context, scene, selection, [&scene] { Prefab::Refresh(scene); });
        if (ImGui::MenuItem("Unpack prefab"))
            SceneEditing::Edit(context, scene, selection, [root] { Prefab::Unpack(root); });
    }

    void PrefabEditing::Drop(EditorContext& context, GameObjectContext* selection, Scene& scene, GameObject parent)
    {
        if (scene.IsRunning() || SceneEditing::Locked(parent)) return;
        const auto* payload = ImGui::GetDragDropPayload();
        if (!payload || !payload->IsDataType("ASSET_HANDLE") || payload->DataSize != sizeof(AssetHandle)) return;
        auto handle = *static_cast<const AssetHandle*>(payload->Data);
        const auto* meta = context.GetEngineContext().AssetLib->GetMeta(handle);
        if (!meta || meta->type != AssetType::Prefab) return;
        if (!ImGui::AcceptDragDropPayload("ASSET_HANDLE")) return;
        SceneEditing::Edit(context, scene, selection, [&scene, handle, parent, selection] {
            auto instance = Prefab::Instantiate(scene, handle, parent);
            if (!instance.IsValid()) return;
            SceneEditing::Select(selection, instance);
        });
    }

    void PrefabEditing::Inspector(EditorContext& context, GameObjectContext* selection, GameObject root)
    {
        if (!Prefab::Source(root).IsValid()) return;
        if (ImGui::Button("Prefab actions")) ImGui::OpenPopup("Prefab options");
        if (ImGui::BeginPopup("Prefab options"))
        {
            ImGui::TextDisabled("%zu overrides", Prefab::Overrides(root));
            Menu(context, selection, root);
            ImGui::EndPopup();
        }
    }
}
