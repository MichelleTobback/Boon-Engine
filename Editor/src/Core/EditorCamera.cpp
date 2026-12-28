#include "Core/EditorCamera.h"
#include "Core/ServiceLocator.h"
#include "Core/Time.h"
#include "Input/Input.h"
#include "Core/EditorContext.h"

using namespace BoonEditor;
using namespace Boon;

BoonEditor::EditorCamera::EditorCamera(EditorContext* context, float width, float height)
    : EditorCamera(context, 2.f, height > 0 ? width / height : 1.f, 0.1f, 10.f){}

BoonEditor::EditorCamera::EditorCamera(EditorContext* context, float size, float aspectRatio, float near, float far)
    : EditorObject(context), m_OrthoCamera{ size, aspectRatio, near, far }, m_PerspCamera{65.f, .05f, 500.f}
{
    m_OrthoTransform.SetLocalPosition(0.f, 0.f, 1.f);
    m_PerspTransform.SetLocalPosition(0.f, 2.f, 5.f);
}

BoonEditor::EditorCamera::~EditorCamera(){}

void BoonEditor::EditorCamera::Update()
{
    if (!m_Active)
        return;

    switch (m_Mode)
    {
    case Boon::Camera::ProjectionType::Orthographic:
        UpdateOrthographicController();
        break;
    case Boon::Camera::ProjectionType::Perspective:
        UpdatePerspectiveController();
        break;
    }
}

void BoonEditor::EditorCamera::Resize(float width, float height)
{
    if (width <= 0 || height <= 0) return;
    float aspect = width / height;
    m_OrthoCamera.SetAspectRatio(aspect);
    m_PerspCamera.SetAspectRatio(aspect);
}

void BoonEditor::EditorCamera::UpdatePerspectiveController()
{
    Input& input{ *GetContext().GetEngineContext().Input };
    Time& time{ *GetContext().GetEngineContext().Time };

    if (!input.IsMouseHeld(Mouse::ButtonRight)) return;

    const float step = time.GetDeltaTime() * (input.IsKeyHeld(Key::LeftShift) ? 10.f : 3.2f);
    const auto motion = input.GetMouseDelta();
    auto angles = m_PerspTransform.GetLocalEulerRotation();
    angles.x = glm::clamp(angles.x - motion.y * .16f, -89.f, 89.f);
    angles.y -= motion.x * .16f;
    m_PerspTransform.SetLocalRotation(angles);
    auto axis = [&](KeyCode positive, KeyCode negative) {
        return float(input.IsKeyDown(positive)) - float(input.IsKeyDown(negative));
    };
    const auto move = m_PerspTransform.GetForward() * axis(Key::W, Key::S)
        + m_PerspTransform.GetRight() * axis(Key::D, Key::A)
        + glm::vec3(0, axis(Key::E, Key::Q), 0);
    m_PerspTransform.Translate(step * move / glm::max(1.f, glm::length(move)));
}

void BoonEditor::EditorCamera::UpdateOrthographicController()
{
    Input& input{ *GetContext().GetEngineContext().Input };
    Time& time{ *GetContext().GetEngineContext().Time };

    static glm::vec2 prevMousePos = { input.GetMouseX(), input.GetMouseY() };
    glm::vec2 mousePos = { input.GetMouseX(), input.GetMouseY() };

    if (m_Active)
    {
        glm::vec3 forwardVector = m_OrthoTransform.GetForward();
        glm::vec3 rightVector = m_OrthoTransform.GetRight();
        glm::vec3 upVector = m_OrthoTransform.GetUp();
        const float moveSpeed = input.IsKeyHeld(Key::LeftShift) ? 0.9f : 0.4f;
        const float rotateSpeed = 15.0f;
        const float dt = time.GetDeltaTime();

        float size = m_OrthoCamera.GetSize();

        // Movement
        if (input.IsKeyHeld(Key::W))
            m_OrthoTransform.Translate(dt * moveSpeed * size * upVector);
        if (input.IsKeyHeld(Key::S))
            m_OrthoTransform.Translate(-dt * moveSpeed * size * upVector);
        if (input.IsKeyHeld(Key::A))
            m_OrthoTransform.Translate(-dt * moveSpeed * size * rightVector);
        if (input.IsKeyHeld(Key::D))
            m_OrthoTransform.Translate(dt * moveSpeed * size * rightVector);

        // Mouse rotation handling
        glm::vec2 deltaMouse = mousePos - prevMousePos;
        if (input.IsMouseHeld(Mouse::ButtonMiddle))
        {
            m_OrthoTransform.Translate({ dt * -deltaMouse.x, dt * deltaMouse.y, 0.f }); // Elevate the camera
        }
        else if (input.IsMouseHeld(Mouse::ButtonRight))
        {
            float zoomFactor = 0.24f; // feel free to tweak

            // Exponential zoom: scales with current zoom level
            size += deltaMouse.y * dt * zoomFactor * size;

            // clamp so we never hit zero or negative zoom
            size = glm::clamp(size, 0.05f, 500.0f);

            m_OrthoCamera.SetSize(size);
        }
    }

    prevMousePos = mousePos;
}

Camera& BoonEditor::EditorCamera::GetCamera()
{
    return m_Mode == Camera::ProjectionType::Orthographic ? m_OrthoCamera : m_PerspCamera;
}

const Camera& BoonEditor::EditorCamera::GetCamera() const
{
    return m_Mode == Camera::ProjectionType::Orthographic ? m_OrthoCamera : m_PerspCamera;
}

const Camera& BoonEditor::EditorCamera::GetOrthographicCamera() const
{
    return m_OrthoCamera;
}

Camera& BoonEditor::EditorCamera::GetOrthographicCamera()
{
    return m_OrthoCamera;
}

const Camera& BoonEditor::EditorCamera::GetPerspectiveCamera() const
{
    return m_PerspCamera;
}

Camera& BoonEditor::EditorCamera::GetPerspectiveCamera()
{
    return m_PerspCamera;
}

TransformComponent& BoonEditor::EditorCamera::GetTransform()
{
    return m_Mode == Camera::ProjectionType::Orthographic ? m_OrthoTransform : m_PerspTransform;
}

const TransformComponent& BoonEditor::EditorCamera::GetTransform() const
{
    return m_Mode == Camera::ProjectionType::Orthographic ? m_OrthoTransform : m_PerspTransform;
}

const TransformComponent& BoonEditor::EditorCamera::GetOrthographicTransform() const
{
    return m_OrthoTransform;
}

TransformComponent& BoonEditor::EditorCamera::GetOrthographicTransform()
{
    return m_OrthoTransform;
}

const TransformComponent& BoonEditor::EditorCamera::GetPerspectiveTransform() const
{
    return m_PerspTransform;
}

TransformComponent& BoonEditor::EditorCamera::GetPerspectiveTransform()
{
    return m_PerspTransform;
}

glm::mat4 BoonEditor::EditorCamera::GetView()
{
    return glm::inverse(GetTransform().GetWorld());
}

void BoonEditor::EditorCamera::SetActive(bool active)
{
    m_Active = active;
}
