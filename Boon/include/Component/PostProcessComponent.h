#pragma once
#include "Core/Boon.h"
#include <glm/glm.hpp>

namespace Boon
{
    BCLASS(Name = "Post processing")
    struct PostProcessComponent final
    {
        BPROPERTY() bool Enabled = true;
        BPROPERTY() bool ToneMap = true;
        BPROPERTY() bool FXAA = true;
        BPROPERTY() bool TAA = false;
        BPROPERTY(RangeMin="0", RangeMax="0.97", Slider) float HistoryWeight = .9f;
        BPROPERTY(RangeMin="0", RangeMax="1", Slider) float Sharpen = 0.f;
        BPROPERTY(RangeMin="0.1", RangeMax="100", Slider) float FocusDistance = 4.f;
        BPROPERTY(RangeMin="0", RangeMax="20", Slider) float FocusRange = 2.f;
        BPROPERTY(RangeMin="0", RangeMax="12", Slider) float DepthOfField = 0.f;
        BPROPERTY(RangeMin="0", RangeMax="1", Slider) float Vignette = 0.f;
        BPROPERTY(RangeMin="0", RangeMax="0.1", Slider) float Grain = 0.f;
        BPROPERTY(RangeMin="-1", RangeMax="1", Slider) float Warmth = 0.f;
        BPROPERTY(ColorPicker) glm::vec3 ShadowTint{1.f};
        BPROPERTY(ColorPicker) glm::vec3 HighlightTint{1.f};
        BPROPERTY(RangeMin="-10", RangeMax="10", Slider) float Exposure = 0.f;
        BPROPERTY(RangeMin="0", RangeMax="3", Slider) float Contrast = 1.f;
        BPROPERTY(RangeMin="0", RangeMax="3", Slider) float Saturation = 1.f;
        BPROPERTY(RangeMin="0", RangeMax="2", Slider) float Bloom = .12f;
        BPROPERTY(RangeMin="0", RangeMax="10", Slider) float BloomThreshold = 1.f;
        BPROPERTY(RangeMin="0", RangeMax="1", Slider) float Occlusion = .6f;
        BPROPERTY(RangeMin="0", RangeMax="5", Slider) float OcclusionRadius = .45f;
        BPROPERTY(ColorPicker) glm::vec3 Tint{1.f};
    };
}
