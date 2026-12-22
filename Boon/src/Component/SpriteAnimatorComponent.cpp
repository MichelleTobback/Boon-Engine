#include "Component/SpriteAnimatorComponent.h"
#include "Component/SpriteRendererComponent.h"

#include "Asset/AssetLibrary.h"

#include "Core/ServiceLocator.h"
#include "Core/Time.h"
#include <cmath>

using namespace Boon;

void Boon::SpriteAnimatorComponent::Awake(GameObject obj)
{
	pRenderer = obj;
}

void Boon::SpriteAnimatorComponent::Update(GameObject obj)
{
	if (!pRenderer.IsValid())
		return;

	Atlas = pRenderer->SpriteAtlasHandle.Instance();
	if (!Atlas)
		return;

	if (Atlas->GetClips().size() <= Clip)
		return;

	SpriteAnimClip& clip = GetClip();

	if (clip.Frames.empty())
		return;

	if (m_Current >= clip.Frames.size())
		m_Current = static_cast<int>(clip.Frames.size()) - 1;

	float frameTime = 1.0f / std::max(clip.FPS, 0.001f);

	m_Timer += obj.GetScene()->GetTime().GetDeltaTime() * clip.Speed;
	if (m_Timer >= frameTime)
	{
		const double steps = std::floor(double(m_Timer) / frameTime);
		m_Timer = std::fmod(m_Timer, frameTime);
		const auto advance = static_cast<size_t>(std::fmod(steps, double(clip.Frames.size())));
		m_Current = static_cast<int>((m_Current + advance) % clip.Frames.size());

		m_Dirty = true;
	}
	if (m_Dirty && Atlas->Exists(clip.Frames[m_Current]))
	{
		pRenderer->Sprite = clip.Frames[m_Current];
		m_Dirty = false;
	}
}

void Boon::SpriteAnimatorComponent::SetClip(int clip, bool restart)
{
	if (Clip == clip)
		return;

	Clip = clip;
	m_Dirty = true;

	if (restart)
	{
		m_Timer = 0.f;
		m_Current = 0;
	}
}

void Boon::SpriteAnimatorComponent::SetClip(std::string_view clip, bool restart)
{
	if (!Atlas)
		return;

	auto idx = Atlas->FindClipIndex(clip);
	if (idx > -1)
		SetClip(idx, restart);
}
