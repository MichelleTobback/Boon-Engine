#pragma once
#include "Core/BoonEditor.h"
#include "Component/SceneComponent.h"
#include <functional>

namespace BoonEditor
{
    class EditorContext;

    struct SceneEditing
    {
        static std::vector<Boon::GameObject> Selected(GameObjectContext* selection);
        static void Select(GameObjectContext* selection, Boon::GameObject object, bool toggle = false);
        static bool Locked(Boon::GameObject object);
        static bool Hidden(Boon::GameObject object);
        static bool IsFolder(Boon::GameObject object);
        static void SetLocked(Boon::GameObject object, bool enabled);
        static void SetHidden(Boon::GameObject object, bool enabled);
        static void SetFolder(Boon::GameObject object, bool enabled);
        static void Edit(EditorContext& context, Boon::Scene& scene, GameObjectContext* selection,
                         std::function<void()> mutation);
    };
}
