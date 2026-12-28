#include "Component/SceneComponent.h"
#include "Component/TransformComponent.h"
#include "Scene/GameObject.h"

#include <glm/gtx/matrix_decompose.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <algorithm>

using namespace Boon;

SceneComponent::SceneComponent(GameObject owner, GameObject parent)
    : m_Owner{ owner }, m_Parent{ parent }, m_pScene{ owner.GetScene() }
{
}

SceneComponent& Boon::SceneComponent::operator=(const SceneComponent& other)
{
    m_Owner = other.m_Owner;
    m_Parent = other.m_Parent;
    m_Children = other.m_Children;
    return *this;
}

// -----------------------------------------------------------------------------
// AttachTo
// -----------------------------------------------------------------------------
void SceneComponent::AttachTo(SceneComponent& p, bool keepWorld)
{
    const GameObject owner = GetOwner();
    GameObject next = p.GetOwner();
    if (m_pScene != p.m_pScene || !owner.IsValid() || !next.IsValid() || GetParent() == next)
        return;
    for (auto ancestor = next; ancestor.IsValid(); ancestor = ancestor.GetParent())
        if (ancestor == owner) return;

    auto& transform = GetOwner().GetTransform();
    glm::vec3 scale, translation, skew;
    glm::quat rotation;
    glm::vec4 perspective;
    if (keepWorld)
    {
        // Read both world matrices before changing any links or invalidating caches.
        const auto parentWorld = next.GetTransform().GetWorld();
        if (std::abs(glm::determinant(parentWorld)) < 1e-10f) return;
        const auto local = glm::inverse(parentWorld) * transform.GetWorld();
        if (!glm::decompose(local, scale, rotation, translation, skew, perspective)) return;
        // A TRS cannot represent shear. Refuse the edit instead of distorting the object.
        if (glm::length(skew) > .0001f) return;
    }
    if (auto old = GetParent(); old.IsValid())
        old.GetComponent<SceneComponent>().RemoveChild(owner);
    m_Parent = next;
    p.AddChild(owner);
    if (keepWorld) transform.SetLocalTransform(translation, rotation, scale);
    transform.SetDirty(TransformComponent::TransformFlag::All, true);
}

// -----------------------------------------------------------------------------
// Detach
// -----------------------------------------------------------------------------
void SceneComponent::Detach(SceneComponent& child)
{
    if (child.m_pScene != m_pScene || child.GetParent() != GetOwner()) return;
    TransformComponent& childTransform = child.GetOwner().GetTransform();

    // Preserve child's world transform before detaching
    glm::mat4 world = childTransform.GetWorld();

    // Remove parent relationship
    child.m_Parent = GameObject();
    RemoveChild(child.GetOwner());

    // Decompose world transform to position, rotation, scale
    glm::vec3 scale, translation, skew;
    glm::quat rotation;
    glm::vec4 perspective;
    if (!glm::decompose(world, scale, rotation, translation, skew, perspective))
    {
        childTransform.SetDirty(TransformComponent::TransformFlag::All, true);
        return;
    }

    // Apply world transform as new local transform
    childTransform.SetLocalPosition(translation);
    childTransform.SetLocalRotation(rotation);
    childTransform.SetLocalScale(scale);

    childTransform.SetDirty(TransformComponent::TransformFlag::All, true);
}

// -----------------------------------------------------------------------------
// Child Management
// -----------------------------------------------------------------------------
void SceneComponent::AddChild(GameObject child)
{
    if (std::find(m_Children.begin(), m_Children.end(), child) == m_Children.end())
        m_Children.push_back(child);
}

void SceneComponent::RemoveChild(GameObject child)
{
    auto it = std::find(m_Children.begin(), m_Children.end(), child);
    if (it != m_Children.end())
        m_Children.erase(it);
}

void Boon::SceneComponent::SetScene(Scene* pScene)
{
    m_pScene = pScene;
    GetOwner().GetTransform().SetDirty(TransformComponent::TransformFlag::All, true);
}

bool SceneComponent::HasChildren() const
{
    return !m_Children.empty();
}

// -----------------------------------------------------------------------------
// Root Queries
// -----------------------------------------------------------------------------
GameObject SceneComponent::GetRootObject()
{
    GameObject current = GetOwner();
    while (!current.IsRoot())
    {
        current = current.GetParent();
    }
    return current;
}

GameObject SceneComponent::GetRootObject() const
{
    GameObject current = GetOwner();
    while (!current.IsRoot())
    {
        current = current.GetParent();
    }
    return current;
}

SceneComponent SceneComponent::GetRoot()
{
    return GetRootObject().GetComponent<SceneComponent>();
}

SceneComponent SceneComponent::GetRoot() const
{
    return GetRootObject().GetComponent<SceneComponent>();
}

// -----------------------------------------------------------------------------
// State Queries
// -----------------------------------------------------------------------------
bool SceneComponent::IsRoot() const
{
    return !GetParent().IsValid();
}
bool Boon::SceneComponent::HasFlagInHierarchy(EditorFlag flag) const
{
    if (EditorFlags & flag) return true;
    for (auto parent = GetParent(); parent.IsValid(); parent = parent.GetParent())
        if (parent.GetComponent<SceneComponent>().EditorFlags & flag) return true;
    return false;
}
