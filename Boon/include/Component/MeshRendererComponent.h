#pragma once

#include "Core/Boon.h"
#include "Asset/AssetRef.h"
#include "Asset/MeshAsset.h"
#include "Asset/MaterialAsset.h"
#include <glm/glm.hpp>

namespace Boon
{
	BCLASS(Name = "Mesh renderer")
	struct MeshRendererComponent final
	{
		BPROPERTY()
		AssetRef<MeshAsset> Mesh;
        BPROPERTY()
        AssetRef<MaterialAsset> MaterialOverride;
        BPROPERTY()
        AssetRef<Texture2DAsset> Albedo;

        // Sparse overrides. An empty handle inherits the global override or imported slot.
        std::vector<AssetHandle> MaterialSlots;

		BPROPERTY(ColorPicker)
		glm::vec3 Tint{ 1.f };

		BPROPERTY()
		bool Visible = true;
	};
}
