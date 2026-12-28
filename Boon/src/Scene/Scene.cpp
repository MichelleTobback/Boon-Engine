#include "Scene/Scene.h"
#include "Audio/SpatialAudio.h"
#include "Component/BoneAttachmentComponent.h"
#include "Scene/GameObject.h"

#include "Component/SceneComponent.h"
#include "Component/NameComponent.h"
#include "Component/ECSLifecycle.h"

#include "Core/EngineContext.h"

#include "Physics/Physics2D.h"

#include <iostream>

using namespace Boon;

Boon::Scene::Scene(const std::string& name, EngineContext* ctx)
	: m_Name{ name }, m_pContext{ ctx }
{
	m_pECSlifecycle = std::make_unique<ECSLifecycleSystem>(*this);
}

GameObject Boon::Scene::Instantiate(UUID uuid, GameObjectID id)
{
	GameObjectID handle{ m_Registry.create(id) };
	GameObject instance{ handle, this };

	SceneComponent& sceneComp = instance.AddComponent<SceneComponent>(instance);
	instance.AddComponent<UUIDComponent>(uuid);
	instance.AddComponent<TransformComponent>(&sceneComp).SetLocalPosition({});
	instance.AddComponent<NameComponent>("GameObject");
	m_EntityMap[uuid] = handle;

	m_OnGameObjectSpawned.Invoke(instance);

	return instance;
}

Boon::Scene::~Scene()
{
	if (m_Running)
		Sleep();

	m_OnDestroying.Invoke();

	while (!m_Commands.empty())
		m_Commands.pop();

	while (!m_ObjectsPendingDestroy.empty())
		m_ObjectsPendingDestroy.pop();

	m_pECSlifecycle.reset();

	m_Registry.clear();
	m_EntityMap.clear();
}

GameObject Boon::Scene::Instantiate(const glm::vec3& pos)
{
	GameObjectID handle{ m_Registry.create() };
	GameObject instance{ handle, this };
	SceneComponent& sceneComp = instance.AddComponent<SceneComponent>(instance);
	UUIDComponent uuid = instance.AddComponent<UUIDComponent>();
	m_EntityMap[uuid.Uuid] = handle;

	instance.AddComponent<TransformComponent>(&sceneComp).SetLocalPosition(pos);
	instance.AddComponent<NameComponent>("GameObject");

	m_OnGameObjectSpawned.Invoke(instance);

	return instance;
}

GameObject Boon::Scene::Instantiate(UUID uuid, const glm::vec3& pos)
{
	GameObjectID handle{ m_Registry.create() };
	GameObject instance{ handle, this };
	SceneComponent& sceneComp = instance.AddComponent<SceneComponent>(instance);
	instance.AddComponent<UUIDComponent>(uuid);
	instance.AddComponent<TransformComponent>(&sceneComp).SetLocalPosition(pos);
	instance.AddComponent<NameComponent>("GameObject");
	m_EntityMap[uuid] = handle;

	m_OnGameObjectSpawned.Invoke(instance);

	return instance;
}

void Boon::Scene::Awake()
{
	m_Running = true;

	m_pECSlifecycle->AwakeAll();

	m_Physics2D.Begin(this);
	m_Physics3D.Begin();
}

void Boon::Scene::Sleep()
{
	if (!m_Running)
		return;

	m_pECSlifecycle->OnEndPlayAll();
	m_Physics2D.End(this);
	m_Audio.reset();
	m_Physics3D.End();
	m_Running = false;
}

void Boon::Scene::Update()
{
	if (m_Running)
	{
		OnUpdate();
	}
}

void Boon::Scene::FixedUpdate()
{
	m_pECSlifecycle->FixedUpdateAll();
	m_Physics2D.Step(this);
	m_Physics3D.Step();
}

void Boon::Scene::OnUpdate()
{
	m_Physics2D.Update(this);
	m_pECSlifecycle->UpdateAll();
}

void Boon::Scene::LateUpdate()
{
	m_pECSlifecycle->LateUpdateAll();
	if (m_Running) BoneAttachmentComponent::UpdateAll(*this);
	if (m_Running) SpatialAudio::UpdateScene(*this, m_Audio);
}

void Boon::Scene::EndUpdate()
{
	ProcessCommands();

	while (!m_ObjectsPendingDestroy.empty())
	{
		UUID uuid = m_ObjectsPendingDestroy.front();
		auto it = m_EntityMap.find(uuid);
		if (it != m_EntityMap.end())
		{
			GameObject removed(it->second, this);
			for (auto child : removed.GetChildren())
				if (child.IsValid()) child.DetachFromParent();
			removed.DetachFromParent();
			m_Physics3D.Remove(it->second);
			m_Registry.destroy(removed);
			m_EntityMap.erase(uuid);
		}
		m_ObjectsPendingDestroy.pop();
	}
}

bool Boon::Scene::Raycast2D(const Ray2D& ray, HitResult2D& result) const
{
	return m_Physics2D.Raycast(ray, result);
}

void Boon::Scene::OnBeginOverlap(GameObject overlapped, GameObject other)
{
	m_pECSlifecycle->BeginOverlap(overlapped, other);
}

void Boon::Scene::OnEndOverlap(GameObject overlapped, GameObject other)
{
	m_pECSlifecycle->EndOverlap(overlapped, other);
}

GameObject Boon::Scene::CreateGameObject(GameObjectID id)
{
	return GameObject(id, this);
}

void Boon::Scene::AwakeComponent(GameObjectID handle, const BClass* pClass)
{
	m_OnComponentAdded.Invoke({ handle, this }, pClass);

	if (!pClass)
		return;

	if (!pClass->awake)
		return;

	if (!m_Registry.valid(handle))
		return;

	GameObject obj{ handle, this };
	pClass->awake(obj);
}

void Boon::Scene::PushCommand(const SceneCommand& cmd)
{
	m_Commands.push(cmd);
}

void Boon::Scene::ProcessCommands()
{
	while (!m_Commands.empty())
	{
		SceneCommand cmd = m_Commands.front();
		m_Commands.pop();

		switch (cmd.Type)
		{
		case SceneCommand::Type::AwakeComponent:
			AwakeComponent(cmd.GameObjectId, cmd.pClass);
			break;
		case SceneCommand::Type::RemoveComponent:
			break;
		}
	}
}

GameObject Boon::Scene::GetGameObject(UUID uuid)
{
	GameObjectID handle = NullGameObject;

	auto it = m_EntityMap.find(uuid);
	if (it != m_EntityMap.end())
		handle = it->second;
	return GameObject(handle, this);
}

void Boon::Scene::ForeachGameObject(const std::function<void(GameObject)>& fn)
{
	for (GameObjectID handle : m_Registry.view<GameObjectID>())
	{
		GameObject obj(handle, this);
		fn(obj);
	}
}

void Boon::Scene::DestroyGameObject(GameObject object)
{
	m_ObjectsPendingDestroy.push(object.GetUUID());
	m_OnGameObjectDestroyed.Invoke(object);
}

const Time& Boon::Scene::GetTime() const
{
	return *m_pContext->Time;
}
