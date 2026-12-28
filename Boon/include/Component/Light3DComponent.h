#pragma once

#include "Core/Boon.h"
#include <glm/glm.hpp>

namespace Boon
{
	BCLASS(Name = "3D light")
	struct Light3DComponent final
	{
		// 0 directional, 1 point, 2 spot. Direction follows the entity's -Z axis.
		BPROPERTY() int Type = 0;
		BPROPERTY(ColorPicker) glm::vec3 Color{ 1.f };
		BPROPERTY() float Intensity = 1.f;
		BPROPERTY() float Range = 10.f;
		BPROPERTY() float ConeAngle = 30.f;
		BPROPERTY() bool CastShadows = false;
		// Zero disables the tint. Punctual physical intensity is in candela.
		BPROPERTY(RangeMin="0", RangeMax="40000") float Temperature = 0.f;
		BPROPERTY() float SourceRadius = .05f;
		BPROPERTY() bool PhysicalFalloff = false;
		// Set to zero for fill lights that should only affect surfaces.
		BPROPERTY(RangeMin="0", RangeMax="4", Slider) float VolumetricStrength = 1.f;
	};
}
