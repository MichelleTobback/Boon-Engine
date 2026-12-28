#pragma once
#include "Core/Boon.h"
#include <glm/glm.hpp>

namespace Boon
{
    // Full local dimensions. Feather is a fraction of the distance from face to center.
    BCLASS(Name = "Fog Volume")
    struct FogVolumeComponent final
    {
        BPROPERTY() bool Enabled = true;
        BPROPERTY() glm::vec3 Size{4.f, 2.f, 4.f};
        BPROPERTY(ColorPicker) glm::vec3 Color{.5f};
        BPROPERTY(RangeMin="0", RangeMax="10", Slider) float Density = .05f;
        BPROPERTY(RangeMin="0", RangeMax="1", Slider) float Feather = .25f;
    };
}
