#include "Core/SceneEditing.h"
#include "Core/EditorContext.h"
#include "Command/EditorCommandQueue.h"
#include <Scene/SceneSerializer.h>
#include <nlohmann/json.hpp>
#include <algorithm>

using namespace Boon;
namespace BoonEditor
{
    std::vector<GameObject> SceneEditing::Selected(GameObjectContext* selection)
    {
        if (!selection || !selection->Get().IsValid()) return {};
        std::vector<GameObject> result{selection->Get()};
        for (auto id : selection->Additional)
            if (auto obj = selection->Get().GetScene()->GetGameObject(id); obj.IsValid())
                result.push_back(obj);
        return result;
    }

    void SceneEditing::Select(GameObjectContext* selection, GameObject object, bool toggle)
    {
        if (!selection) return;
        auto& current = selection->Get();
        if (!toggle || !object.IsValid() || !current.IsValid() || current.GetScene() != object.GetScene())
        {
            selection->Set(object);
            return;
        }
        auto ids = selection->Additional;
        if (object == current)
        {
            if (ids.empty()) { selection->Set({}); return; }
            object = current.GetScene()->GetGameObject(ids.back());
            ids.pop_back();
        }
        else if (std::erase(ids, object.GetUUID())) object = current;
        else ids.push_back(current.GetUUID());
        selection->SetGroup(object, std::move(ids));
    }

    bool SceneEditing::Locked(GameObject obj)
    {
        return obj.IsValid() && obj.GetComponent<SceneComponent>().HasFlagInHierarchy(SceneComponent::Locked);
    }
    bool SceneEditing::Hidden(GameObject obj)
    {
        return obj.IsValid() && obj.GetComponent<SceneComponent>().HasFlagInHierarchy(SceneComponent::Hidden);
    }
    bool SceneEditing::IsFolder(GameObject obj)
    {
        return obj.IsValid() && (obj.GetComponent<SceneComponent>().EditorFlags & SceneComponent::Folder);
    }
    static void SetFlag(GameObject obj, uint8_t flag, bool enabled)
    {
        if (!obj.IsValid() || obj.GetScene()->IsRunning()) return;
        auto& flags = obj.GetComponent<SceneComponent>().EditorFlags;
        if (enabled) flags |= flag;
        else flags &= ~flag;
    }
    void SceneEditing::SetFolder(GameObject obj, bool on) { SetFlag(obj, SceneComponent::Folder, on); }
    void SceneEditing::SetLocked(GameObject obj, bool on) { SetFlag(obj, SceneComponent::Locked, on); }
    void SceneEditing::SetHidden(GameObject obj, bool on) { SetFlag(obj, SceneComponent::Hidden, on); }

    namespace
    {
        using Json = nlohmann::json;
        struct Change
        {
            std::vector<UUID> Selection;
            std::unordered_map<uint64_t, Json> Objects;

            Change(Scene& scene, GameObjectContext* selection)
            {
                for (auto obj : SceneEditing::Selected(selection)) Selection.push_back(obj.GetUUID());
                auto doc = SceneSerializer(scene).Snapshot();
                for (auto& obj : doc.at("objects"))
                {
                    uint64_t id = obj.at("uuid");
                    Objects.emplace(id, std::move(obj));
                }
            }

            void Restore(Scene& scene, GameObjectContext* selection, const Change& other) const
            {
                SceneSerializer serializer(scene);
                auto doc = serializer.Snapshot();
                auto& objects = doc.at("objects");
                objects.erase(std::remove_if(objects.begin(), objects.end(), [&](const Json& obj) {
                    return other.Objects.contains(obj.at("uuid").get<uint64_t>());
                }), objects.end());
                for (auto& [id, obj] : Objects) objects.push_back(obj);
                serializer.Restore(std::move(doc));
                if (!selection) return;
                if (Selection.empty()) selection->Set({});
                else selection->SetGroup(scene.GetGameObject(Selection.front()),
                    std::vector<UUID>(Selection.begin() + 1, Selection.end()));
            }
        };
    }

    void SceneEditing::Edit(EditorContext& context, Scene& scene, GameObjectContext* selection,
                            std::function<void()> mutation)
    {
        if (scene.IsRunning()) return;
        auto* queue = context.GetCommandQueue();
        queue->Push<ActionCommand>([queue, &scene, selection, mutation = std::move(mutation)] {
            if (scene.IsRunning()) return;
            auto before = std::make_shared<Change>(scene, selection);
            mutation();
            SceneSerializer(scene).FlushEdits(); // Finish deferred destroys before capturing the redo state.
            auto after = std::make_shared<Change>(scene, selection);
            // Bound history size to affected records, even for large scenes.
            std::erase_if(before->Objects, [&](const auto& pair) {
                auto it = after->Objects.find(pair.first);
                if (it == after->Objects.end() || it->second != pair.second) return false;
                after->Objects.erase(it);
                return true;
            });
            if (before->Objects.empty() && after->Objects.empty()) return;
            queue->Push<EditorActionCommand>([&scene, selection, before, after, first = true]() mutable {
                if (!first) after->Restore(scene, selection, *before);
                first = false;
            }, [&scene, selection, before, after] { before->Restore(scene, selection, *after); });
        });
    }
}
