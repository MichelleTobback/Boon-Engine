#include "Component/CameraComponent.h"

using namespace Boon;

Boon::CameraComponent::CameraComponent(bool viewportSize)
	: CameraComponent(Boon::Camera(), viewportSize){}

Boon::CameraComponent::CameraComponent(const Boon::Camera& camera, bool viewportSize)
	: Camera{ camera }, ViewportSize{viewportSize}
{
	
}

Boon::CameraComponent::~CameraComponent()
{
	
}