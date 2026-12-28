#pragma once
#include "Core/Boon.h"
#include <glm/glm.hpp>

namespace Boon
{
    // Static box projection, centered on the object's world position.
    BCLASS(Name = "Reflection probe")
    struct ReflectionProbeComponent final
    {
        BPROPERTY() bool Enabled = true;
        BPROPERTY() glm::vec3 Size{ 8.f, 4.f, 8.f };
        BPROPERTY(RangeMin="0", RangeMax="4", Slider) float Intensity = 1.f;
        BPROPERTY(RangeMin="0", RangeMax="1", Slider) float Diffuse = .25f;
        BPROPERTY() float BlendDistance = .5f;
        BPROPERTY() int Revision = 0; // increment to recapture after edits
    };
}
