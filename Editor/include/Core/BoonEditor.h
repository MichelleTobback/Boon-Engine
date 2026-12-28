#pragma once
#include "ObjectContext.h"

#include <Scene/Scene.h>
#include <Scene/GameObject.h>
#include <Asset/Asset.h>

namespace BoonEditor
{
	using SceneContext = ObjectContext<Boon::Scene*>;
	class GameObjectContext final : public ObjectContext<Boon::GameObject>
    {
    public:
        void Set(const Boon::GameObject& primary)
        {
            Additional.clear();
            ObjectContext::Set(primary);
        }
        void SetGroup(const Boon::GameObject& primary, std::vector<Boon::UUID> additional)
        {
            Additional = std::move(additional);
            ObjectContext::Set(primary);
        }
        std::vector<Boon::UUID> Additional;
    };
	using AssetContext = ObjectContext<Boon::AssetHandle>;

	enum class EditorPlayState
	{
		Edit, Play, Pause
	};
}