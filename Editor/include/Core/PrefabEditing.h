#pragma once
#include "Core/BoonEditor.h"
#include <Scene/Scene.h>

namespace BoonEditor
{
    class EditorContext;
    class PrefabEditing final
    {
    public:
        static void Menu(EditorContext&, GameObjectContext*, Boon::GameObject);
        static void Drop(EditorContext&, GameObjectContext*, Boon::Scene&, Boon::GameObject parent = {});
        static void Inspector(EditorContext&, GameObjectContext*, Boon::GameObject);
    };
}
