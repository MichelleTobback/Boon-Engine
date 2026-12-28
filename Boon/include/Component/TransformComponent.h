#pragma once
#include <glm/glm.hpp>

#define GLM_ENABLE_EXPERIMENTAL

#ifdef _MSC_VER
#pragma warning(push)
#pragma warning(disable: 4201)
#endif

#include <glm/gtc/quaternion.hpp>
#include <glm/gtx/quaternion.hpp>

#ifdef _MSC_VER
#pragma warning(pop)
#endif

#include "Reflection/BClassBase.h"

namespace Boon
{
	class SceneComponent;
	BCLASS(HideInInspector)
	class TransformComponent
	{
	public:
		BCLASS_BODY()

		enum class TransformFlag : uint32_t
		{
			None = 0,

			Position = 1 << 0,
			Rotation = 1 << 1,
			Scale = 1 << 2,

			Forward = 1 << 3,
			Up = 1 << 4,
			Right = 1 << 6,

			World = 1 << 5,

			All = 0xffffffff
		};
		TransformComponent() = default;
		TransformComponent(SceneComponent* owner);
		~TransformComponent() = default;

		TransformComponent(const TransformComponent& other) = default;
		TransformComponent(TransformComponent&& other) = default;
		TransformComponent& operator=(const TransformComponent& other) = default;
		TransformComponent& operator=(TransformComponent&& other) = default;

		const glm::mat4& GetWorld();
		const glm::vec3& GetWorldPosition();
		const glm::vec3& GetLocalPosition() const;
		const glm::quat& GetWorldRotation();
		const glm::quat& GetLocalRotation() const;
		const glm::vec3& GetWorldEulerRotation();
		const glm::vec3& GetLocalEulerRotation() const;
		const glm::vec3& GetWorldScale();
		const glm::vec3& GetLocalScale() const;

		void SetLocalPosition(float x, float y, float z);
		void SetLocalPosition(const glm::vec3& position);
		void SetLocalRotation(float x, float y, float z);
		void SetLocalRotation(const glm::quat& rotation);
		void SetLocalRotation(const glm::vec3& rotation);
		void SetLocalScale(float x, float y, float z);
		void SetLocalScale(const glm::vec3& scale);
		void SetLocalTransform(const glm::vec3& position, const glm::vec3& euler, const glm::vec3& scale);
		void SetLocalTransform(const glm::vec3& position, const glm::quat& rotation, const glm::vec3& scale);

		void Translate(float x, float y, float z);
		void Translate(const glm::vec3& translation);
		void Rotate(float x, float y, float z);
		void Rotate(const glm::quat& rotation);
		void Rotate(const glm::vec3& rotation);
		void Scale(float x, float y, float z);
		void Scale(const glm::vec3& scale);

		void RotateTowards(const glm::vec3 direction);
		void RotateToPoint(const glm::vec3 point);

		const glm::vec3& GetForward();
		const glm::vec3& GetUp();
		const glm::vec3& GetRight();

	protected:
		void SetChildrenDirty(TransformFlag flag);

	private:
		void RecalculateWorldPosition();
		void RecalculateWorldRotation();
		void RecalculateWorldScale();
		void RecalculateWorldTransform();
		void SetDirty(TransformFlag flag, bool isDirty);
		bool IsDirty(TransformFlag flag) const;

		void RecalculateForward();
		void RecalculateUp();
		void RecalculateRight();

		glm::mat4 m_WorldTransform{};

		BPROPERTY(HideInInspector)
		glm::vec3 m_LocalPosition{};
		glm::vec3 m_WorldPosition{};

		glm::quat m_LocalRotQ{1.f, 0.f, 0.f, 0.f};
		glm::quat m_WorldRotQ{};

		BPROPERTY(HideInInspector)
		glm::vec3 m_LocalEuler{};
		glm::vec3 m_WorldEuler{};

		BPROPERTY(HideInInspector)
		glm::vec3 m_LocalScale{ 1.f, 1.f, 1.f };
		glm::vec3 m_WorldScale{};

		glm::vec3 m_Forward{ 0.f, 0.f, -1.f };
		glm::vec3 m_Up{ 0.f, 1.f, 0.f };
		glm::vec3 m_Right{ 1.f, 0.f, 0.f };

		TransformFlag m_DirtyFlags{ TransformFlag::All };

		friend class GameObject;
		friend class SceneComponent;
		friend class SceneSerializer;
		SceneComponent* m_Owner = nullptr;
	};
}