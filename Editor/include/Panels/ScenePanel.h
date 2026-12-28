#pragma once
#include "EditorPanel.h"
#include "Core/BoonEditor.h"
#include "Core/SceneEditing.h"

#include <memory>
#include <unordered_set>

namespace Boon
{
	class Scene;
}

using namespace Boon;

namespace BoonEditor
{
	class ScenePanel final : public EditorPanel
	{
	public:
		ScenePanel(EditorContext* pContext, const std::string& name, SceneContext* pScene, GameObjectContext* pSelectedGameObject);
		virtual ~ScenePanel() = default;

		virtual void Update() override {}

	protected:
		virtual void OnRenderUI() override;

	private:
		void DrawGameObjectNode(GameObject gameObject);
		void AddGameObjectPopup(GameObject parent);

		SceneContext* m_pSceneContext;
		GameObjectContext* m_pSelectionContext;
		UUID m_DraggedGameObject{ 0u };
        std::unordered_set<UUID> m_Selected;
        char m_Filter[96]{};
        void DuplicateSelection();
        void Reparent(GameObject object, GameObject parent);
        void DeleteSelection();
	};
}
