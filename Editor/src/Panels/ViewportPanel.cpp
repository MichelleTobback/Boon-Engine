#include "Panels/ViewportPanel.h"
#include "UI/UI.h"

#include "DebugRenderer/DebugRenderer.h"

#include <Renderer/SceneRenderer.h>
#include <Renderer/Framebuffer.h>

#include <Core/EditorContext.h>
#include <Command/EditorCommandQueue.h>
#include <Command/SceneCommands.h>
#include <Renderer/Renderer3D.h>
#include "DebugRenderer/Selection3D.h"
#include "Core/SceneEditing.h"
#include "Core/PrefabEditing.h"
#include "Core/Snap3D.h"
#include "Scene/Prefab.h"
#include <Asset/AssetLibrary.h>
#include <fstream>
#include <nlohmann/json.hpp>

#include <Core/ServiceLocator.h>
#include <Input/Input.h>

#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>

#include <cmath>
#include <cfloat>
#include <algorithm>

using namespace BoonEditor;

BoonEditor::ViewportPanel::ViewportPanel(
    EditorContext* pContext,
    const std::string& name,
    SceneContext* pSceneContext,
    GameObjectContext* pSelection)
    : EditorPanel(pContext, name),
    m_pSceneContext(pSceneContext),
    m_pSelectionContext(pSelection),
    m_Camera(pContext, 0, 0)
{
    m_Camera.SetActive(true);
    const auto path = pContext->GetCurrentProjectConfig().Runtime.ProjectRoot / "generated/CameraBookmarks.json";
    if (std::ifstream input(path); input)
    {
        const auto data = nlohmann::json::parse(input, nullptr, false);
        if (data.is_array() && data.size() == m_CameraBookmarks.size())
            for (size_t i = 0; i < data.size(); ++i)
            {
                const auto& b = data[i];
                if (!b.is_array() || b.size() != 6 ||
                    !std::all_of(b.begin(), b.end(), [](const auto& v) { return v.is_number(); })) continue;
                m_CameraBookmarks[i] = {{b[0].get<float>(), b[1].get<float>(), b[2].get<float>()},
                    {b[3].get<float>(), b[4].get<float>(), b[5].get<float>()}, true};
            }
    }

    SceneRendererCreateInfo rendererDesc{};
    rendererDesc.pScene = pSceneContext->Get();
    rendererDesc.AssetLib = pContext->GetEngineContext().AssetLib;
    m_pRenderer = std::make_unique<SceneRenderer>(rendererDesc);
    m_pRenderer->EditorVisibility = true;
    m_pDebugRenderer = std::make_unique<DebugRenderer>(
        pSceneContext->Get(),
        m_pRenderer->GetOutputTarget());

    m_pToolbar = std::make_unique<ViewportToolbar>(
        pContext,
        std::string(name).append("toolbar"));

    m_Settings.DebugRenderLayers |= DebugRenderLayer::Disabled;

    pSceneContext->AddOnContextChangedCallback(
        [this](Scene* pScene)
        {
            m_pRenderer->SetContext(pScene);
            m_pDebugRenderer->SetContext(pScene);
        });
}

BoonEditor::ViewportPanel::~ViewportPanel()
{
}

ViewportCanvasContext BoonEditor::ViewportPanel::CreateCanvasContext() const
{
    ViewportCanvasContext context{};
    context.Viewport = const_cast<ViewportPanel*>(this);
    context.Size = m_ViewportSize;
    context.MousePosition = m_MousePosition;
    context.Hovered = m_ViewportHovered;
    context.Focused = m_ViewportFocused;
    return context;
}

void BoonEditor::ViewportPanel::SetCanvasRenderer(IViewportCanvasRenderer* renderer)
{
    m_pCanvasRenderer = renderer;

    if (m_pCanvasRenderer)
        m_pCanvasRenderer->OnViewportCanvasResize(m_ViewportSize);
}

void BoonEditor::ViewportPanel::ClearCanvasRenderer(IViewportCanvasRenderer* renderer)
{
    if (!renderer || m_pCanvasRenderer == renderer)
        m_pCanvasRenderer = nullptr;
}

void BoonEditor::ViewportPanel::Update()
{
    if (m_ViewportHovered && !(m_pCanvasRenderer && m_pCanvasRenderer->CanRenderViewport()))
        m_Camera.Update();



    float mx = ImGui::GetMousePos().x;
    float my = ImGui::GetMousePos().y;

    mx -= m_ViewportImagePosition.x;
    my -= m_ViewportImagePosition.y;

    my = m_ViewportSize.y - my;

    int mouseX = static_cast<int>(mx);
    int mouseY = static_cast<int>(my);

    m_MousePosition.x = static_cast<float>(mouseX);
    m_MousePosition.y = static_cast<float>(mouseY);

    const bool mouseInsideViewport =
        mouseX >= 0 &&
        mouseY >= 0 &&
        mouseX < static_cast<int>(m_ViewportSize.x) &&
        mouseY < static_cast<int>(m_ViewportSize.y);

    if (!m_pCanvasRenderer && mouseInsideViewport)
    {
        int pixelData = m_pRenderer->GetOutputTarget()->ReadPixel(1, mouseX, mouseY);

        m_HoveredGameObject =
            pixelData < 0
            ? GameObject()
            : GameObject(static_cast<GameObjectID>(pixelData), m_pSceneContext->Get());

    }

    if (m_pCanvasRenderer && m_pCanvasRenderer->CanRenderViewport())
    {
        m_pCanvasRenderer->OnViewportCanvasUpdate(CreateCanvasContext());
    }
    else
    {
        if (m_Camera.GetActive())
            m_pRenderer->Render(&m_Camera.GetCamera(), &m_Camera.GetTransform());
        else
            m_pRenderer->Render();

        m_pDebugRenderer->Render(m_Settings);
    }
}

void BoonEditor::ViewportPanel::SetContext(SceneContext* pContext)
{
    m_pSceneContext = pContext;

    m_pRenderer->SetContext(pContext->Get());
    m_pDebugRenderer->SetContext(pContext->Get());
}

void BoonEditor::ViewportPanel::OnRenderUI()
{
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2{ 0.0f, 0.0f });

    ImGuiWindowFlags flags =
        ImGuiWindowFlags_NoCollapse |
        ImGuiWindowFlags_NoScrollbar |
        ImGuiWindowFlags_NoScrollWithMouse;

    //ImGui::Begin("Viewport", nullptr, flags);

    constexpr float toolbarHeight = 22.0f;

    ImVec2 fullAvail = ImGui::GetContentRegionAvail();

    if (fullAvail.x < 100.0f || fullAvail.y < 100.0f)
    {
        ImGui::PopStyleVar();
        return;
    }

    ImVec2 toolbarPos = ImGui::GetCursorScreenPos();
    ImVec2 toolbarSize(fullAvail.x, toolbarHeight);

    ImGui::InvisibleButton(
        "##viewport_toolbar_strip_drag_area",
        toolbarSize
    );

    ImVec2 toolbarMin = toolbarPos;
    ImVec2 toolbarMax(
        toolbarPos.x + toolbarSize.x,
        toolbarPos.y + toolbarSize.y
    );

    ImDrawList* drawList = ImGui::GetWindowDrawList();

    ImVec2 padding = {12.f, 5.f};
    drawList->AddRectFilled(
        { toolbarMin.x - padding.x, toolbarMin.y - padding.y },
        { toolbarMax.x + padding.x, toolbarMax.y + padding.y },
        ImGui::GetColorU32(ImGuiCol_ChildBg)
    );

    //drawList->AddLine(
    //    ImVec2(toolbarMin.x, toolbarMax.y - 1.0f),
    //    ImVec2(toolbarMax.x, toolbarMax.y - 1.0f),
    //    ImGui::GetColorU32(ImGuiCol_Border)
    //);

    m_pToolbar->OnRender(
        glm::vec2{ toolbarMin.x, toolbarMin.y },
        glm::vec2{ toolbarMax.x, toolbarMax.y }
    );

    // ─────────────────────────────────────────────
    // Viewport image/canvas area below toolbar
    // ─────────────────────────────────────────────

    ImVec2 viewportPanelSize = ImGui::GetContentRegionAvail();
    ImVec2 imagePos = ImGui::GetCursorScreenPos();

    glm::vec2 minBound{
        imagePos.x,
        imagePos.y
    };

    glm::vec2 maxBound{
        imagePos.x + viewportPanelSize.x,
        imagePos.y + viewportPanelSize.y
    };

    glm::vec2 bounds{
        glm::max(
            glm::vec2{ viewportPanelSize.x, viewportPanelSize.y },
            glm::vec2{ 100.0f, 100.0f }
        )
    };

    m_ViewportBounds[0] = minBound;
    m_ViewportBounds[1] = maxBound;

    m_ViewportFocused = ImGui::IsWindowFocused();
    m_ViewportHovered = ImGui::IsWindowHovered();

    // Viewport-only navigation shortcuts; never steal focus from text editors.
    const bool textEditing = ImGui::GetIO().WantTextInput;
    if (m_Camera.GetActive() && !m_pCanvasRenderer && m_ViewportHovered && !textEditing &&
        m_Camera.GetMode() == Camera::ProjectionType::Perspective)
    {
        // Ctrl+Shift+digit stores/restores a camera bookmark without
        // conflicting with the transform mode shortcuts (1/2/3).
        for (int key = 0; key < 10; ++key)
        {
            const ImGuiKey k = key == 0 ? ImGuiKey_0 : static_cast<ImGuiKey>(ImGuiKey_0 + key);
            if (!ImGui::IsKeyPressed(k) || !ImGui::GetIO().KeyCtrl || !ImGui::GetIO().KeyShift) continue;
            auto& bookmark = m_CameraBookmarks[static_cast<size_t>(key)];
            if (ImGui::GetIO().KeyAlt)
            {
                bookmark.Position = m_Camera.GetTransform().GetLocalPosition();
                bookmark.Rotation = m_Camera.GetTransform().GetLocalEulerRotation();
                bookmark.Valid = true;
                nlohmann::json saved = nlohmann::json::array();
                for (auto& slot : m_CameraBookmarks)
                    if (!slot.Valid) saved.push_back(nullptr);
                    else saved.push_back({slot.Position.x, slot.Position.y, slot.Position.z,
                                          slot.Rotation.x, slot.Rotation.y, slot.Rotation.z});
                std::ofstream(GetContext().GetCurrentProjectConfig().Runtime.ProjectRoot /
                    "generated/CameraBookmarks.json") << saved.dump(2);
            }
            else if (bookmark.Valid)
            {
                m_Camera.GetTransform().SetLocalPosition(bookmark.Position);
                m_Camera.GetTransform().SetLocalRotation(bookmark.Rotation);
            }
        }
    }
    if (m_Camera.GetActive() && !m_pCanvasRenderer && m_ViewportHovered && !textEditing && m_pSelectionContext &&
        m_pSelectionContext->IsValid() && m_pSelectionContext->Get().IsValid() &&
        m_Camera.GetMode() == Camera::ProjectionType::Perspective)
    {
        auto group = TransformGroup::Capture(SceneEditing::Selected(m_pSelectionContext), false);
        const auto target = group.Members.empty() ? m_pSelectionContext->Get().GetTransform().GetWorldPosition() : group.Pivot;
        if (ImGui::IsKeyPressed(ImGuiKey_F))
        {
            const glm::vec3 forward = m_Camera.GetTransform().GetForward();
            float distance = 5.f;
            for (auto& member : group.Members)
                distance = std::max(distance, 2.5f * glm::distance(member.World, target) + 1.f);
            m_Camera.GetTransform().SetLocalPosition(target - forward * distance);
        }
        if (ImGui::IsMouseDown(ImGuiMouseButton_Left) && ImGui::GetIO().KeyAlt &&
            !ImGui::IsMouseDown(ImGuiMouseButton_Right))
        {
            const ImVec2 d = ImGui::GetIO().MouseDelta;
            const glm::vec3 offset = m_Camera.GetTransform().GetWorldPosition() - target;
            const float radius = glm::length(offset);
            if (radius > 0.001f && (d.x != 0.f || d.y != 0.f))
            {
                float yaw = std::atan2(offset.x, offset.z) - d.x * 0.01f;
                float pitch = std::asin(glm::clamp(offset.y / radius, -1.0f, 1.0f)) + d.y * 0.01f;
                pitch = glm::clamp(pitch, -1.5f, 1.5f);
                const glm::vec3 next = target + glm::vec3(std::sin(yaw) * std::cos(pitch),
                    std::sin(pitch), std::cos(yaw) * std::cos(pitch)) * radius;
                m_Camera.GetTransform().SetLocalPosition(next);
                m_Camera.GetTransform().SetLocalRotation(glm::degrees(-pitch), glm::degrees(yaw), 0.f);
            }
        }
    }

    if ((std::abs(bounds.x - m_ViewportSize.x) > FLT_EPSILON ||
        std::abs(bounds.y - m_ViewportSize.y) > FLT_EPSILON) &&
        !ImGui::IsMouseDown(ImGuiMouseButton_Left))
    {
        m_pRenderer->SetViewport(bounds.x, bounds.y);
        m_Camera.Resize(bounds.x, bounds.y);

        m_ViewportSize = { bounds.x, bounds.y };

        if (m_pCanvasRenderer)
            m_pCanvasRenderer->OnViewportCanvasResize(m_ViewportSize);
    }

    m_ViewportImagePosition = { imagePos.x, imagePos.y };

    if (m_pCanvasRenderer && m_pCanvasRenderer->CanRenderViewport())
    {
        ImVec2 canvasPos = ImGui::GetCursorScreenPos();

        ImGui::InvisibleButton(
            "##viewport_asset_canvas_host",
            ImVec2{ m_ViewportSize.x, m_ViewportSize.y }
        );

        ImGui::SetCursorScreenPos(canvasPos);

        m_pCanvasRenderer->OnViewportCanvasRenderUI(
            CreateCanvasContext()
        );

        ImGui::SetCursorScreenPos(
            ImVec2(
                canvasPos.x,
                canvasPos.y + m_ViewportSize.y
            )
        );
    }
    else
    {
        uint64_t textureID =
            m_pRenderer
            ->GetOutputTarget()
            ->GetColorAttachmentRendererID();

        ImGui::Image(
            reinterpret_cast<void*>(
                static_cast<uintptr_t>(textureID)
                ),
            ImVec2{ m_ViewportSize.x, m_ViewportSize.y },
            ImVec2{ 0.0f, 1.0f },
            ImVec2{ 1.0f, 0.0f }
        );
    }

    // Keep the manipulator in the viewport layer so it cannot steal clicks from
    // the scene renderer's ID picking.  It is deliberately drawn after the image.
    const bool dragging = m_GizmoAxis >= 0;
    DrawTransformGizmo();
    const bool orbiting = ImGui::GetIO().KeyAlt && ImGui::IsMouseDown(ImGuiMouseButton_Left);
    if (!dragging && !orbiting && m_GizmoAxis < 0 && !m_pCanvasRenderer && ImGui::IsItemHovered() &&
        ImGui::IsMouseClicked(ImGuiMouseButton_Left) && !ImGui::IsMouseDown(ImGuiMouseButton_Right))
    {
        if (!SceneEditing::Locked(m_HoveredGameObject) && !SceneEditing::Hidden(m_HoveredGameObject))
            SceneEditing::Select(m_pSelectionContext, m_HoveredGameObject, ImGui::GetIO().KeyCtrl);
    }

    if (m_pToolbar->GetActiveSetting() == ViewportToolbarSetting::Camera)
    {
        const float panelWidth = 260.0f;
        const float panelGap = 6.0f;

        float panelX = maxBound.x - panelWidth - panelGap;
        float panelY = toolbarMax.y + panelGap;

        CameraSettings(panelX, panelY, panelWidth);
    }
    else if (m_pToolbar->GetActiveSetting() == ViewportToolbarSetting::Visibility)
    {
        const float panelWidth = 260.0f;
        const float panelGap = 6.0f;

        float panelX = maxBound.x - panelWidth - panelGap;
        float panelY = toolbarMax.y + panelGap;

        VisibilitySettings(panelX, panelY, panelWidth);
    }

    //ImGui::End();
    ImGui::PopStyleVar();
}

void BoonEditor::ViewportPanel::PlaceDroppedPrefab(AssetHandle handle)
{
    if (m_pCanvasRenderer || !m_Camera.GetActive() || !m_pSceneContext->Get() ||
        m_ViewportSize.x <= 0 || m_ViewportSize.y <= 0) return;
    auto* meta = GetContext().GetEngineContext().AssetLib->GetMeta(handle);
    if (!meta || meta->type != AssetType::Prefab) return;
    const auto mouse = ImGui::GetMousePos();
    const auto pointInImage = glm::vec2(mouse.x, mouse.y) - m_ViewportImagePosition;
    if (pointInImage.x < 0 || pointInImage.y < 0 ||
        pointInImage.x >= m_ViewportSize.x || pointInImage.y >= m_ViewportSize.y) return;
    const auto cursor = ImGui::GetMousePos();
    const auto ndc = ((glm::vec2(cursor.x, cursor.y) - m_ViewportImagePosition) / m_ViewportSize * 2.f - 1.f)
        * glm::vec2(1,-1);
    const auto inverse = glm::inverse(m_Camera.GetCamera().GetProjection() * m_Camera.GetView());
    const auto point = inverse * glm::vec4(ndc, 0, 1);
    auto position = glm::vec3(point) / point.w;
    if (m_Camera.GetMode() == Camera::ProjectionType::Perspective)
    {
        const auto eye = m_Camera.GetTransform().GetWorldPosition();
        const auto ray = glm::normalize(position - eye);
        position = eye + ray * 4.f;
        if (auto hit = Snap3D::Pick(*m_pSceneContext->Get(), {}, eye, ray, Snap3D::Mode::Surface))
                position = hit.Position;
    }
    else position.z = 0;
    auto* scene = m_pSceneContext->Get();
    SceneEditing::Edit(GetContext(), *scene, m_pSelectionContext, [this, scene, handle, position] {
        auto instance = Prefab::Instantiate(*scene, handle);
        if (!instance.IsValid()) return;
        instance.GetTransform().SetLocalPosition(position);
        SceneEditing::Select(m_pSelectionContext, instance);
    });
}

void BoonEditor::ViewportPanel::DrawTransformGizmo()
{
    if (!m_Camera.GetActive() || m_Camera.GetMode() != Camera::ProjectionType::Perspective ||
        !m_pSelectionContext || !m_pSelectionContext->IsValid() || !m_pSelectionContext->Get().IsValid() ||
        m_pCanvasRenderer || m_ViewportSize.x < 32.f)
    {
        m_GizmoAxis = -1;
        return;
    }
    GameObject object = m_pSelectionContext->Get();
    if (SceneEditing::Locked(object) || SceneEditing::Hidden(object))
    {
        m_GizmoAxis = -1;
        return;
    }
    const auto selected = SceneEditing::Selected(m_pSelectionContext);
    const auto group = TransformGroup::Capture(selected, !m_GizmoWorld);
    if (group.Members.empty()) { m_GizmoAxis = -1; return; }
    auto& scene = *object.GetScene();
    if (m_DragScene != &scene) m_GizmoAxis = -1;
    const auto pivot = group.Pivot;
    const auto vp = m_Camera.GetCamera().GetProjection() * m_Camera.GetView();
    const auto origin = vp * glm::vec4(pivot, 1);
    if (origin.w < .001f || glm::abs(origin.z) > origin.w)
    {
        m_GizmoAxis = -1;
        return;
    }
    const auto project = [&](glm::vec4 p)
    {
        return m_ViewportImagePosition + m_ViewportSize *
            (glm::vec2(.5f) + glm::vec2(.5f,-.5f) * glm::vec2(p) / p.w);
    };
    const glm::vec2 center = project(origin);
    const auto mouse = ImGui::GetMousePos();
    const glm::vec2 cursor(mouse.x, mouse.y);
    auto* draw = ImGui::GetWindowDrawList();
    const bool interactive = ImGui::IsItemHovered() && !ImGui::GetIO().WantTextInput && !ImGui::GetIO().KeyAlt &&
        !ImGui::IsMouseDown(ImGuiMouseButton_Right);
    if (interactive && m_GizmoAxis < 0 && !ImGui::GetIO().KeyCtrl)
    {
        if (ImGui::IsKeyPressed(ImGuiKey_1)) m_GizmoMode = GizmoMode::Translate;
        if (ImGui::IsKeyPressed(ImGuiKey_2)) m_GizmoMode = GizmoMode::Rotate;
        if (ImGui::IsKeyPressed(ImGuiKey_3)) m_GizmoMode = GizmoMode::Scale;
        if (ImGui::IsKeyPressed(ImGuiKey_X)) m_GizmoWorld = !m_GizmoWorld;
    }
    const auto mode = m_GizmoMode;
    const bool localAxes = !m_GizmoWorld;
    const auto basis = glm::mat4_cast(m_GizmoAxis < 0 ? group.Basis : m_GizmoInitial.Basis);
    const ImU32 colors[] = {IM_COL32(251,77,76,255), IM_COL32(89,227,136,255), IM_COL32(83,156,255,255)};
    draw->PushClipRect({m_ViewportBounds[0].x,m_ViewportBounds[0].y},
                       {m_ViewportBounds[1].x,m_ViewportBounds[1].y}, true);
    for (auto member : selected)
        if (!SceneEditing::Hidden(member)) DrawSelection3D(member, vp, m_ViewportImagePosition, m_ViewportSize, draw);
    for (int i = 0; i < 3; ++i)
    {
        // Differentiate the perspective divide to obtain pixels per local unit.
        const auto axis = vp * basis[i];
        const auto screen = glm::vec2(.5f,-.5f) * m_ViewportSize *
            glm::vec2(axis * origin.w - origin * axis.w) / (origin.w * origin.w);
        const float pixels = glm::length(screen);
        if (pixels < .01f) continue;
        const auto direction = screen / pixels;
        const auto tip = center + direction * 72.f;
        const bool hover = interactive && glm::distance(cursor,tip) <= 11.f;
        const auto color = hover || m_GizmoAxis == i ? IM_COL32(255,215,95,255) : colors[i];
        draw->AddLine({center.x,center.y},{tip.x,tip.y},color,3.f);
        draw->AddCircleFilled({tip.x,tip.y},8.f,color);
        const char* labels[] = {"X","Y","Z"};
        draw->AddText({tip.x+9,tip.y-8},color,labels[i]);
        if (hover && m_GizmoAxis < 0 && ImGui::IsMouseClicked(ImGuiMouseButton_Left))
        {
            m_GizmoAxis = i;
            m_GizmoDragStart = cursor;
            m_GizmoDirection = direction;
            m_GizmoUnitsPerPixel = mode == GizmoMode::Rotate ? .6f : 1.f / pixels;
            m_GizmoInitial = group;
            m_DragScene = &scene;
        }
    }
    const char* modes[] = {"1 Move", "2 Rotate", "3 Scale"};
    const auto caption = std::string(modes[static_cast<int>(mode)]) + (localAxes ? "  Local" : "  World");
    draw->AddText({center.x + 10,center.y + 12},IM_COL32_WHITE,caption.c_str());
    draw->PopClipRect();

    if (m_GizmoAxis < 0) return;
    if (ImGui::IsKeyPressed(ImGuiKey_Escape) || !ImGui::IsMousePosValid())
    {
        m_GizmoInitial.Apply(scene);
        m_GizmoAxis = -1;
        return;
    }
    float delta = glm::dot(cursor - m_GizmoDragStart, m_GizmoDirection) * m_GizmoUnitsPerPixel;
    if (ImGui::GetIO().KeyCtrl)
    {
        const float step = mode == GizmoMode::Rotate ? m_RotateSnap :
            (mode == GizmoMode::Scale ? m_ScaleSnap : m_TranslateSnap);
        delta = std::round(delta / step) * step;
    }
    const glm::vec3 axis = basis[m_GizmoAxis];
    glm::vec3 offset(0), scale(1);
    glm::quat turn(1,0,0,0);
    if (mode == GizmoMode::Translate)
    {
        offset = axis * delta;
        if (ImGui::IsKeyDown(ImGuiKey_V) || ImGui::IsKeyDown(ImGuiKey_S))
        {
            const auto ndc = ((cursor - m_ViewportImagePosition) / m_ViewportSize * 2.f - 1.f) * glm::vec2(1,-1);
            const auto point = glm::inverse(vp) * glm::vec4(ndc, 0, 1);
            const auto eye = m_Camera.GetTransform().GetWorldPosition();
            const auto hit = Snap3D::Pick(scene, m_GizmoInitial, eye, glm::vec3(point) / point.w - eye,
                ImGui::IsKeyDown(ImGuiKey_V) ? Snap3D::Mode::Vertex : Snap3D::Mode::Surface);
            if (hit) offset = hit.Position - m_GizmoInitial.Pivot;
        }
    }
    else if (mode == GizmoMode::Rotate) turn = glm::angleAxis(glm::radians(delta), axis);
    else scale[m_GizmoAxis] = std::max(.01f, 1.f + delta);
    const bool changed = offset != glm::vec3(0) || scale != glm::vec3(1) || turn != glm::quat(1,0,0,0);
    auto result = changed ? m_GizmoInitial.Moved(offset, turn, scale) : m_GizmoInitial;
    result.Apply(scene);
    if (ImGui::IsMouseDown(ImGuiMouseButton_Left)) return;
    if (changed)
        GetContext().GetCommandQueue()->Push<EditorActionCommand>(
            [&scene, result] { result.Apply(scene); },
            [&scene, start = m_GizmoInitial] { start.Apply(scene); });
    m_GizmoAxis = -1;
}

void BoonEditor::ViewportPanel::CameraSettings(float posX, float posY, float maxWidth)
{
    ImVec2 panelPos = ImVec2(posX, posY);

    ImGui::SetNextWindowPos(panelPos);
    ImGui::SetNextWindowSizeConstraints(ImVec2(maxWidth, 0), ImVec2(maxWidth, FLT_MAX));
    ImGui::SetNextWindowBgAlpha(0.94f);

    ImGui::Begin(
        "Camera Toolbar",
        nullptr,
        ImGuiWindowFlags_NoDecoration |
        ImGuiWindowFlags_AlwaysAutoResize |
        ImGuiWindowFlags_NoSavedSettings |
        ImGuiWindowFlags_NoMove |
        ImGuiWindowFlags_NoFocusOnAppearing |
        ImGuiWindowFlags_NoNav);

    ImGui::TextUnformatted("Camera Settings");
    auto& stats = m_pRenderer->GetRenderer3D();
    ImGui::Text("Geometry %u draws / %u submitted", stats.GetDrawCount(), stats.GetSubmittedCount());
    ImGui::Text("Culled %u   Saved draws %u", stats.Culled, stats.Batched);
    ImGui::Text("Shadow draws %u   Post %u", stats.ShadowDraws, stats.PostDraws);
    ImGui::Text("Probe captures %u   Probe draws %u", stats.ProbeCaptures, stats.ProbeDraws);
    ImGui::Text("Indirect draws %u   Fog draws %u", stats.IndirectDraws, stats.VolumeDraws);
    if (stats.VolumeDraws)
        ImGui::Text("Fog %u x %u   Steps %u   Boxes %u", stats.VolumeWidth, stats.VolumeHeight,
                    stats.VolumeSteps, stats.VolumeCount);
    if (stats.TemporalActive)
        ImGui::Text("TAA frames %u   History %s",stats.TemporalSamples,stats.HistoryUsed ? "on" : "reset");
    ImGui::Text("3D CPU %.2f ms   GPU %.2f ms", stats.CpuMs, stats.GpuMs);
    ImGui::Checkbox("Frustum culling", &stats.Culling);
    ImGui::Checkbox("Instancing", &stats.Instancing);
    ImGui::Text("Lights %u   Shadow views %u", stats.Lights, stats.ShadowViews);
    const char* modes[] = {"Shaded","World normals","Depth","Roughness","Metallic","Direct light",
                           "Shadow visibility","Shadow atlas","Ambient occlusion","Bloom","Cascades",
                           "Indirect light","Contact shadows","Volume scattering","Fog opacity",
                           "Motion vectors","History acceptance"};
    UI::Combo("View", stats.DebugView, modes, IM_ARRAYSIZE(modes));
    ImGui::Separator();
    ImGui::TextDisabled("RMB + WASD, Q/E down/up");
    ImGui::TextDisabled("1 Move   2 Rotate   3 Scale");
    ImGui::TextDisabled("X Local/World   Ctrl Snap");
    ImGui::TextDisabled("F Focus   Alt + LMB Orbit");
    ImGui::Separator();

    ImGui::TextDisabled("Drag + S surface / V vertex");
    ImGui::TextDisabled("F frame selection");
    ImGui::TextWrapped("Ctrl+Shift+0-9 recalls a view. Add Alt to store.");
    ImGui::TextUnformatted("Gizmo snapping");
    ImGui::DragFloat("Move step", &m_TranslateSnap, .01f, .001f, 100.f, "%.3f");
    ImGui::DragFloat("Rotate step", &m_RotateSnap, .1f, .1f, 180.f, "%.2f deg");
    ImGui::DragFloat("Scale step", &m_ScaleSnap, .01f, .001f, 10.f, "%.3f");
    m_TranslateSnap = std::max(.001f, m_TranslateSnap);
    m_RotateSnap = std::max(.1f, m_RotateSnap);
    m_ScaleSnap = std::max(.001f, m_ScaleSnap);
    ImGui::TextDisabled("Ctrl+Shift+Alt+digit saves camera; Ctrl+Shift+digit restores");
    ImGui::Separator();

    Camera& camera = m_Camera.GetCamera();

    int projectionType = static_cast<int>(camera.GetProjectionType());
    const char* projectionTypes[] = { "Perspective", "Orthographic" };

    if (UI::Combo("Mode", projectionType, projectionTypes, IM_ARRAYSIZE(projectionTypes)))
        m_Camera.SetMode(static_cast<Camera::ProjectionType>(projectionType));

    switch (camera.GetProjectionType())
    {
    case Camera::ProjectionType::Perspective:
    {
        float fov = camera.GetFov();

        if (UI::SliderFloat("FOV", fov, 1.0f, 180.0f))
            camera.SetFov(fov);

        break;
    }

    case Camera::ProjectionType::Orthographic:
    {
        float size = camera.GetSize();

        if (UI::SliderFloat("size", size, 1.0f, 100.0f))
            camera.SetSize(size);

        break;
    }
    }

    float value = camera.GetNear();
    if (UI::DragFloat("near", value))
        camera.SetNear(value);

    value = camera.GetFar();
    if (UI::DragFloat("far", value))
        camera.SetFar(value);

    ImGui::End();
}

void BoonEditor::ViewportPanel::VisibilitySettings(float posX, float posY, float maxWidth)
{
    ImVec2 panelPos = ImVec2(posX, posY);

    ImGui::SetNextWindowPos(panelPos);
    ImGui::SetNextWindowSizeConstraints(ImVec2(maxWidth, 0), ImVec2(maxWidth, FLT_MAX));
    ImGui::SetNextWindowBgAlpha(0.55f);

    ImGui::Begin(
        "Visibility Toolbar",
        nullptr,
        ImGuiWindowFlags_NoDecoration |
        ImGuiWindowFlags_AlwaysAutoResize |
        ImGuiWindowFlags_NoSavedSettings |
        ImGuiWindowFlags_NoMove |
        ImGuiWindowFlags_NoFocusOnAppearing |
        ImGuiWindowFlags_NoNav);

    ImGui::TextUnformatted("Visibility Settings");
    ImGui::Separator();

    ImGui::TextUnformatted("Layers");

    bool isSet = !(m_Settings.DebugRenderLayers & DebugRenderLayer::Disabled);
    if (UI::Checkbox("Enabled", isSet))
    {
        if (isSet)
            m_Settings.DebugRenderLayers &= ~DebugRenderLayer::Disabled;
        else
            m_Settings.DebugRenderLayers |= DebugRenderLayer::Disabled;
    }

    isSet = m_Settings.DebugRenderLayers & DebugRenderLayer::Default;
    if (UI::Checkbox("Default", isSet))
    {
        if (isSet)
            m_Settings.DebugRenderLayers |= DebugRenderLayer::Default;
        else
            m_Settings.DebugRenderLayers &= ~DebugRenderLayer::Default;
    }

    isSet = m_Settings.DebugRenderLayers & DebugRenderLayer::Collision;
    if (UI::Checkbox("Collision", isSet))
    {
        if (isSet)
            m_Settings.DebugRenderLayers |= DebugRenderLayer::Collision;
        else
            m_Settings.DebugRenderLayers &= ~DebugRenderLayer::Collision;
    }

    isSet = m_Settings.DebugRenderLayers & DebugRenderLayer::Gizmos;
    if (UI::Checkbox("Gizmos", isSet))
    {
        if (isSet)
            m_Settings.DebugRenderLayers |= DebugRenderLayer::Gizmos;
        else
            m_Settings.DebugRenderLayers &= ~DebugRenderLayer::Gizmos;
    }

    ImGui::End();
}
