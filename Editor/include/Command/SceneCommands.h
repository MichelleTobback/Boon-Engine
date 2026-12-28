#pragma once
#include "EditorCommand.h"
#include "Scene/Scene.h"
#include "Scene/GameObject.h"
#include "Scene/BRef.h"

using namespace Boon;

namespace BoonEditor
{
    class SetBRefPropertyCommand final : public EditorCommand
    {
    public:
        SetBRefPropertyCommand(GameObject owner, const BClass* component, size_t offset,
                               GameObject oldTarget, GameObject newTarget)
            : m_Owner(owner), m_Component(component), m_Offset(offset), m_Old(oldTarget), m_New(newTarget) {}
        void Execute() override { Apply(m_New); }
        void Undo() override { Apply(m_Old); }
    private:
        void Apply(GameObject value)
        {
            if (!m_Owner.IsValid() || !m_Owner.HasComponentByClass(m_Component)) return;
            auto* base = static_cast<uint8_t*>(m_Owner.GetComponentByClass(m_Component));
            reinterpret_cast<BRefBase*>(base + m_Offset)->Set(value.IsValid() ? value : GameObject());
        }
        GameObject m_Owner;
        const BClass* m_Component;
        size_t m_Offset;
        GameObject m_Old, m_New;
    };

	template<typename TComp, typename TValue>
	class ComponentValueCommand final : public EditorCommand
	{
	public:
		using Func = std::function<void(TComp&, const TValue&)>;
		explicit ComponentValueCommand(GameObject obj, const TValue& originalValue, const TValue& newValue, Func fnSetter)
			: m_GameObject{ obj }, m_OriginalValue{ originalValue }, m_NewValue{ newValue }, m_FnSetter{fnSetter} { }
		virtual ~ComponentValueCommand() override = default;

		virtual void Execute() override
		{
			if (!m_GameObject.IsValid())
				return;

			if (!m_GameObject.HasComponent<TComp>())
				return;

			if (m_FnSetter)
				m_FnSetter(m_GameObject.GetComponent<TComp>(), m_NewValue);
		}

		virtual void Undo() override
		{
			if (!m_GameObject.IsValid())
				return;

			if (!m_GameObject.HasComponent<TComp>())
				return;

			if (m_FnSetter)
				m_FnSetter(m_GameObject.GetComponent<TComp>(), m_OriginalValue);
		}

	private:
		GameObject m_GameObject;
		TValue m_OriginalValue;
		TValue m_NewValue;
		Func m_FnSetter;
	};

	typedef ComponentValueCommand<TransformComponent, glm::vec3> TransformValueCommand;
}
