#pragma once
#include "Core/Boon.h"
#include "Asset/AssetRef.h"
#include "Asset/TextureAsset.h"
#include <glm/glm.hpp>

namespace Boon
{
    BCLASS(Name = "Environment")
    struct EnvironmentComponent final
    {
        BPROPERTY() bool Enabled = true;
        BPROPERTY(RangeMin="1", RangeMax="16", Slider) int Anisotropy = 8;
        BPROPERTY() AssetRef<Texture2DAsset> Sky;
        BPROPERTY(ColorPicker) glm::vec3 SkyTint{1.f};
        BPROPERTY(ColorPicker) glm::vec3 FogColor{.11f, .14f, .18f};
        BPROPERTY(RangeMin="0", RangeMax="10", Slider) float SkyIntensity = 1.f;
        BPROPERTY(RangeMin="0", RangeMax="1", Slider) float Ambient = .045f;
        BPROPERTY(RangeMin="0", RangeMax="1", Slider) float FogDensity = .015f;
        BPROPERTY(RangeMin="-100", RangeMax="100", Slider) float FogHeight = 0.f;
        BPROPERTY(RangeMin="0", RangeMax="10", Slider) float HeightFalloff = .1f;
        BPROPERTY(RangeMin="0", RangeMax="1", Slider) float Scattering = .08f;
        BPROPERTY(RangeMin="0", RangeMax="500", Slider) float ShadowDistance = 45.f;
        BPROPERTY(RangeMin="0", RangeMax="10", Slider) float ShadowBias = 1.f;
        BPROPERTY(RangeMin="128", RangeMax="1024", Slider) int ShadowResolution = 512;
        BPROPERTY(RangeMin="1", RangeMax="3", Slider) int Cascades = 3;
        BPROPERTY(RangeMin="0", RangeMax="0.3", Slider) float CascadeBlend = 0.f;
        BPROPERTY(RangeMin="0", RangeMax="3", Slider) float SunAngularRadius = 0.f;
        BPROPERTY(RangeMin="0", RangeMax="2", Slider) int ShadowFilter = 1;
        BPROPERTY(RangeMin="1", RangeMax="64", Slider) int VolumeSteps = 12;
        BPROPERTY() bool VolumeHalfResolution = false;
        BPROPERTY(RangeMin="-0.85", RangeMax="0.85", Slider) float PhaseAnisotropy = 0.f;
        BPROPERTY(RangeMin="0", RangeMax="1", Slider) float VolumeJitter = 0.f;
        BPROPERTY(RangeMin="0", RangeMax="500", Slider) float VolumeDistance = 0.f;
        BPROPERTY(RangeMin="0", RangeMax="4", Slider) float IndirectStrength = 0.f;
        BPROPERTY(RangeMin="0.1", RangeMax="5", Slider) float IndirectRadius = 1.f;
        BPROPERTY(RangeMin="0", RangeMax="1", Slider) float ContactStrength = 0.f;
        BPROPERTY(RangeMin="0.01", RangeMax="1", Slider) float ContactLength = .2f;
    };
}
