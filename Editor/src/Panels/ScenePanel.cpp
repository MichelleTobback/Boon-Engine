#include "Core/PrefabEditing.h"
#include <Scene/Prefab.h>
#include "Panels/ScenePanel.h"
#include <Core/EditorContext.h>
#include <Command/EditorCommandQueue.h>
#include <Scene/SceneSerializer.h>
#include <imgui_internal.h>

#include <Component/UUIDComponent.h>
#include <Component/NameComponent.h>
#include <Component/SceneComponent.h>
#include <Component/SpriteRendererComponent.h>
#include <Component/CameraComponent.h>
#include <Component/Rigidbody2D.h>
#include <Component/MeshRendererComponent.h>
#include <Component/Light3DComponent.h>

#include <UI/IconsFontAwesome7.h>

#include <imgui.h>

using namespace BoonEditor;

namespace
{
	constexpr const char* GameObjectPayloadName = "BOON_GAMEOBJECT_PAYLOAD";

	static const char* GetGameObjectIcon(GameObject gameObject)
	{
		if (gameObject.HasComponent<CameraComponent>())
			return ICON_FA_VIDEO;

		if (gameObject.HasComponent<Rigidbody2D>())
			return ICON_FA_CUBES_STACKED;

		if (gameObject.HasComponent<SpriteRendererComponent>())
			return ICON_FA_IMAGE;

		return ICON_FA_CUBE;
	}

	static ImVec4 GetMutedTextColor()
	{
		ImVec4 color = ImGui::GetStyleColorVec4(ImGuiCol_Text);
		color.w *= 0.55f;
		return color;
	}
}

ScenePanel::ScenePanel(
	EditorContext* pContext,
	const std::string& name,
	SceneContext* pScene,
	GameObjectContext* pSelectedGameObject)
	: EditorPanel(pContext, name)
	, m_pSceneContext{ pScene }
	, m_pSelectionContext{ pSelectedGameObject }
{
    m_pSelectionContext->AddOnContextChangedCallback([this](GameObject& selected) {
	        m_Selected.clear();
        for (auto object : SceneEditing::Selected(m_pSelectionContext))
            if (object.IsValid()) m_Selected.insert(object.GetUUID());
    });
}

void ScenePanel::Reparent(GameObject object, GameObject parent)
{
    if (!object.IsValid() || object == parent) return;
    if (SceneEditing::Locked(object) || SceneEditing::Locked(parent)) return;
    auto previous = object.GetParent();
    if (previous == parent || (!parent.IsValid() && !previous.IsValid())) return;
    for (auto node = parent; node.IsValid(); node = node.GetParent())
        if (node == object) return;
    // Defer link changes until the hierarchy has finished iterating the children.
    auto apply = [object](GameObject target) mutable {
        if (!object.IsValid()) return;
        if (target.IsValid()) object.AttachTo(target, true);
        else object.DetachFromParent();
    };
    SceneEditing::Edit(GetContext(), *m_pSceneContext->Get(), m_pSelectionContext,
        [=]() mutable { apply(parent); });
}

void ScenePanel::DeleteSelection()
{
    auto* scene = m_pSceneContext->Get();
    auto selected = SceneEditing::Selected(m_pSelectionContext);
    if (selected.empty()) return;
    std::vector<GameObject> doomed;
    std::function<void(GameObject)> gather = [&](GameObject object) {
        if (!object.IsValid()) return;
        doomed.push_back(object);
        if (object.HasComponent<SceneComponent>())
            for (auto child : object.GetComponent<SceneComponent>()) gather(child);
    };
    for (auto object : selected) {
        bool covered = false;
        for (auto parent = object.GetParent(); parent.IsValid(); parent = parent.GetParent())
            if (std::find_if(selected.begin(), selected.end(), [parent](GameObject x) { return x == parent; }) != selected.end()) { covered = true; break; }
        if (!covered) gather(object);
    }
    if (std::any_of(doomed.begin(), doomed.end(), SceneEditing::Locked)) return;
    SceneEditing::Edit(GetContext(), *scene, m_pSelectionContext, [this, doomed]() mutable {
        for (auto it = doomed.rbegin(); it != doomed.rend(); ++it)
            if (it->IsValid() && !SceneEditing::Locked(*it)) it->Destroy();
        m_pSelectionContext->Set(GameObject());
    });
}

void ScenePanel::DuplicateSelection()
{
    auto* scene = m_pSceneContext->Get();
    auto selection = SceneEditing::Selected(m_pSelectionContext);
    if (selection.empty() || std::any_of(selection.begin(), selection.end(), SceneEditing::Locked)) return;
    SceneEditing::Edit(GetContext(), *scene, m_pSelectionContext, [this, scene, selection]() mutable {
        auto copies = SceneSerializer(*scene).Duplicate(selection);
        if (copies.empty()) return;
        bool toggle = false;
        for (auto obj : copies)
        {
            if (std::find(copies.begin(), copies.end(), obj.GetParent()) != copies.end()) continue;
            SceneEditing::Select(m_pSelectionContext, obj, toggle);
            toggle = true;
        }
    });
}

void ScenePanel::OnRenderUI()
{
	ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(7.0f, 5.0f));
	ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(6.0f, 5.0f));

	ImVec4 childBg = ImGui::GetStyleColorVec4(ImGuiCol_ChildBg);
	ImVec4 border = ImGui::GetStyleColorVec4(ImGuiCol_Border);
	ImVec4 menuBg = ImGui::GetStyleColorVec4(ImGuiCol_MenuBarBg);
	ImVec4 header = ImGui::GetStyleColorVec4(ImGuiCol_Header);
	ImVec4 headerHovered = ImGui::GetStyleColorVec4(ImGuiCol_HeaderHovered);
	ImVec4 headerActive = ImGui::GetStyleColorVec4(ImGuiCol_HeaderActive);
	ImVec4 textDisabled = ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled);

	childBg.x *= 0.52f;
	childBg.y *= 0.52f;
	childBg.z *= 0.52f;

	menuBg.x *= 0.82f;
	menuBg.y *= 0.82f;
	menuBg.z *= 0.82f;

	border.w *= 1.35f;

	ImGui::PushStyleColor(ImGuiCol_ChildBg, childBg);
	ImGui::PushStyleColor(ImGuiCol_Border, border);

	ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 8.0f);
	ImGui::PushStyleVar(ImGuiStyleVar_ChildBorderSize, 1.0f);
	ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));

	if (ImGui::BeginChild(
		"##SceneHierarchyFrame",
		ImVec2(0.0f, 0.0f),
		true,
		ImGuiWindowFlags_MenuBar))
	{
		if (ImGui::BeginMenuBar())
		{
			ImGui::TextUnformatted("Scene Hierarchy");

			ImGui::SameLine();

			float menuWidth =
				ImGui::CalcTextSize(ICON_FA_PLUS).x +
				ImGui::GetStyle().FramePadding.x * 2.0f +
				12.0f;

			float rightAlign =
				ImGui::GetWindowWidth() -
				menuWidth -
				ImGui::GetStyle().WindowPadding.x * 2.0f;

			if (rightAlign > ImGui::GetCursorPosX())
				ImGui::SetCursorPosX(rightAlign);

			ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(10.0f, 6.0f));

			if (ImGui::BeginMenu(ICON_FA_PLUS))
			{
				AddGameObjectPopup(GameObject());
				ImGui::EndMenu();
			}

			ImGui::PopStyleVar();

			ImGui::EndMenuBar();
		}

        ImGui::SetNextItemWidth(-1);
        ImGui::InputTextWithHint("##findScene", "Find object...", m_Filter, sizeof(m_Filter));
        if (ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows) && !ImGui::GetIO().WantTextInput &&
            ImGui::GetIO().KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_D))
            DuplicateSelection();
        if (ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows) && !ImGui::GetIO().WantTextInput &&
            ImGui::IsKeyPressed(ImGuiKey_Delete)) DeleteSelection();

		ImGui::Separator();

		ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(2.0f, 6.0f));

		ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(25.0f, 25.0f));
		ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(8.0f, 6.0f));

		if (ImGui::BeginChild(
			"##SceneHierarchyTree",
			ImVec2(0.0f, 0.0f),
			false))
		{
			if (ImGui::BeginPopupContextWindow(
				"ScenePanelContextMenu",
				ImGuiPopupFlags_MouseButtonRight |
				ImGuiPopupFlags_NoOpenOverItems))
			{
				AddGameObjectPopup(GameObject());
				ImGui::EndPopup();
			}

			if (ImGui::BeginDragDropTargetCustom(ImGui::GetCurrentWindow()->InnerRect, ImGui::GetID("##hierarchyDrop")))
            {
                PrefabEditing::Drop(GetContext(), m_pSelectionContext, *m_pSceneContext->Get());
				if (const ImGuiPayload* payload =
					ImGui::AcceptDragDropPayload(GameObjectPayloadName))
				{
					if (payload->DataSize == sizeof(UUID))
					{
						UUID droppedUuid =
							*static_cast<UUID*>(payload->Data);

						if (droppedUuid.IsValid())
						{
							GameObject droppedObject =
								m_pSceneContext->Get()->GetGameObject(droppedUuid);

							if (droppedObject.IsValid())
								Reparent(droppedObject, GameObject());
						}
					}
				}

				ImGui::EndDragDropTarget();
			}

			ImGui::PushStyleColor(ImGuiCol_Header, header);
			ImGui::PushStyleColor(ImGuiCol_HeaderHovered, headerHovered);
			ImGui::PushStyleColor(ImGuiCol_HeaderActive, headerActive);

			ImGui::PushStyleVar(ImGuiStyleVar_IndentSpacing, 12.0f);
			ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(4.0f, 4.0f));

            // Registry iteration order changes when an undo restores a detached subtree.
            std::vector<GameObject> rows;
            m_pSceneContext->Get()->ForeachGameObject([&](GameObject obj) {
                if (m_Filter[0] || obj.IsRoot()) rows.push_back(obj);
            });
            std::sort(rows.begin(), rows.end(), [](GameObject a, GameObject b) {
                return entt::to_entity(GameObjectID(a)) < entt::to_entity(GameObjectID(b));
            });
            for (auto object : rows) DrawGameObjectNode(object);

			ImGui::PopStyleVar(2);
			ImGui::PopStyleColor(3);
		}

		ImGui::EndChild();

		ImGui::PopStyleVar(3);
	}

	ImGui::EndChild();

	ImGui::PopStyleVar(3);
	ImGui::PopStyleColor(2);

	ImGui::PopStyleVar(2);
}

void ScenePanel::DrawGameObjectNode(GameObject gameObject)
{
	if (!gameObject.IsValid())
		return;

	if (!gameObject.HasComponent<NameComponent>())
		gameObject.AddComponent<NameComponent>();

	const UUID uuid = gameObject.GetUUID();

	auto& nameComponent = gameObject.GetComponent<NameComponent>();
	const std::string& gameObjectName = nameComponent.Name.empty()
		? std::string("Unnamed GameObject")
		: nameComponent.Name;

	SceneComponent& sceneComponent = gameObject.GetComponent<SceneComponent>();
	if (m_Filter[0] && !ImStristr(gameObjectName.c_str(), nullptr, m_Filter, nullptr)) return;
    const bool hasChildren = !m_Filter[0] && sceneComponent.begin() != sceneComponent.end();

	ImGuiTreeNodeFlags flags =
		ImGuiTreeNodeFlags_OpenOnArrow |
		ImGuiTreeNodeFlags_SpanFullWidth;

	if (!hasChildren)
		flags |= ImGuiTreeNodeFlags_Leaf | ImGuiTreeNodeFlags_NoTreePushOnOpen;

	if (m_Selected.contains(uuid))
		flags |= ImGuiTreeNodeFlags_Selected;

	ImGui::PushID(static_cast<int>(static_cast<uint64_t>(uuid)));

	const char* icon = SceneEditing::IsFolder(gameObject) ? ICON_FA_FOLDER :
        (Prefab::Source(gameObject).IsValid() ? ICON_FA_CUBES : GetGameObjectIcon(gameObject));

	ImGui::AlignTextToFramePadding();

	const bool opened = ImGui::TreeNodeEx(
		reinterpret_cast<void*>(static_cast<uint64_t>(uuid)),
		flags,
		"%s %s%s%s", icon, gameObjectName.c_str(),
        SceneEditing::Locked(gameObject) ? "  [locked]" : "",
        SceneEditing::Hidden(gameObject) ? "  [hidden]" : "");

    // A drag must leave the inspector bound to its original object.
    if (ImGui::IsItemHovered() && ImGui::IsMouseReleased(ImGuiMouseButton_Left) &&
        !ImGui::GetDragDropPayload() && ImGui::GetIO().MouseDragMaxDistanceSqr[0] < 36.f)
    {
        SceneEditing::Select(m_pSelectionContext, gameObject, ImGui::GetIO().KeyCtrl);
    }

	bool entityDeleted = false;

	if (ImGui::BeginPopupContextItem())
	{
		ImGui::TextDisabled("%s", gameObjectName.c_str());
		ImGui::Separator();

        auto& scene = *gameObject.GetScene();
        const auto flags = gameObject.GetComponent<SceneComponent>().EditorFlags;
        if (ImGui::MenuItem(flags & SceneComponent::Locked ? "Unlock" : "Lock"))
            SceneEditing::Edit(GetContext(), scene, m_pSelectionContext, [=] {
                SceneEditing::SetLocked(gameObject, !(flags & SceneComponent::Locked));
            });
        if (ImGui::MenuItem(flags & SceneComponent::Hidden ? "Show" : "Hide"))
            SceneEditing::Edit(GetContext(), scene, m_pSelectionContext, [=] {
                SceneEditing::SetHidden(gameObject, !(flags & SceneComponent::Hidden));
            });
        ImGui::BeginDisabled(SceneEditing::Locked(gameObject) || scene.IsRunning());
        AddGameObjectPopup(gameObject);
        PrefabEditing::Menu(GetContext(), m_pSelectionContext, gameObject);
        ImGui::Separator();

		if (ImGui::MenuItem("Duplicate", "Ctrl+D"))
        {
            if (!m_Selected.contains(uuid)) m_pSelectionContext->Set(gameObject);
            DuplicateSelection();
        }
        if (!gameObject.IsRoot() && ImGui::MenuItem("Detach")) Reparent(gameObject, GameObject());

		if (ImGui::MenuItem("Delete"))
			entityDeleted = true;
        ImGui::EndDisabled();

		ImGui::EndPopup();
	}

	if (ImGui::BeginDragDropSource(ImGuiDragDropFlags_SourceAllowNullID))
	{
		m_DraggedGameObject = uuid;

		ImGui::SetDragDropPayload(
			GameObjectPayloadName,
			&m_DraggedGameObject,
			sizeof(UUID));

		ImGui::Text("%s  %s", icon, gameObjectName.c_str());

		ImGui::EndDragDropSource();
	}

	if (ImGui::BeginDragDropTarget())
    {
        PrefabEditing::Drop(GetContext(), m_pSelectionContext, *gameObject.GetScene(), gameObject);
		if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload(GameObjectPayloadName))
		{
			if (payload->DataSize == sizeof(UUID))
			{
				UUID droppedUuid = *static_cast<UUID*>(payload->Data);

				if (droppedUuid.IsValid())
				{
					GameObject droppedObject = m_pSceneContext->Get()->GetGameObject(droppedUuid);

                    Reparent(droppedObject, gameObject);
				}
			}
		}

		ImGui::EndDragDropTarget();
	}

	if (hasChildren && opened)
	{
		for (const auto& child : sceneComponent)
		{
			if (child.IsValid())
				DrawGameObjectNode(child);
		}

		ImGui::TreePop();
	}

	if (entityDeleted)
    {
        if (!m_Selected.contains(uuid)) m_pSelectionContext->Set(gameObject);
        DeleteSelection();
	}

	ImGui::PopID();
}

void ScenePanel::AddGameObjectPopup(GameObject parent)
{
    auto* scene = m_pSceneContext->Get();
    if (!scene || scene->IsRunning() || !ImGui::BeginMenu("Create")) return;
    const auto item = [&](const char* label, std::function<void(GameObject)> configure = {}) {
        if (!ImGui::MenuItem(label)) return;
        SceneEditing::Edit(GetContext(), *scene, m_pSelectionContext, [=, this] {
            auto instance = scene->Instantiate();
            instance.GetComponent<NameComponent>().Name = label;
            if (configure) configure(instance);
            if (parent.IsValid()) instance.AttachTo(parent);
            m_pSelectionContext->Set(instance);
        });
    };
    item("Empty GameObject");
    item("Folder", [](GameObject o) { SceneEditing::SetFolder(o, true); });
    if (ImGui::BeginMenu("Renderer"))
    {
        item("Cube", [](GameObject o) { o.AddComponent<MeshRendererComponent>(); });
        item("Sprite", [](GameObject o) { o.AddComponent<SpriteRendererComponent>(); });
        ImGui::EndMenu();
    }
    if (ImGui::BeginMenu("Light"))
    {
        item("Directional Light", [](GameObject o) {
            o.AddComponent<Light3DComponent>().Type = 0;
            o.GetTransform().SetLocalRotation(-45.f, -30.f, 0.f);
        });
        item("Point Light", [](GameObject o) {
            o.AddComponent<Light3DComponent>().Type = 1;
            o.GetTransform().SetLocalPosition(0, 2, 0);
        });
        item("Spot Light", [](GameObject o) {
            o.AddComponent<Light3DComponent>().Type = 2;
            o.GetTransform().SetLocalPosition(0, 2, 2);
            o.GetTransform().SetLocalRotation(-20, 180, 0);
        });
        ImGui::EndMenu();
    }
    if (ImGui::BeginMenu("Camera"))
    {
        item("Orthographic Camera", [](GameObject o) { o.AddComponent<CameraComponent>(Camera(1.f,1.2f,.1f,1.f)); });
        item("Perspective Camera", [](GameObject o) { o.AddComponent<CameraComponent>(Camera(90.f,.1f,10.f)); });
        ImGui::EndMenu();
    }
    ImGui::EndMenu();
}
