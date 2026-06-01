#pragma once
#include "AppState.h"
#include <Core/EngineContext.h>

#include <memory>

namespace Boon
{
	class AppStateMachine final
	{
	public:
		AppStateMachine();
		virtual ~AppStateMachine() = default;

		AppStateMachine(const AppStateMachine& other) = delete;
		AppStateMachine(AppStateMachine&& other) = delete;
		AppStateMachine& operator=(const AppStateMachine& other) = delete;
		AppStateMachine& operator=(AppStateMachine&& other) = delete;

		void RequestStateChange(const std::shared_ptr<AppState>& pState);
		void PushState(const std::shared_ptr<AppState>& pState, EngineContext& ctx);
		void Shutdown();

		void Update();
		void EndUpdate(EngineContext& ctx);
		void Render();

	private:
		std::shared_ptr<AppState> m_pState;
		std::shared_ptr<AppState> m_pRequestState{nullptr};
	};
}