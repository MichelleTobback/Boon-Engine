#pragma once

#include <glm/glm.hpp>

namespace Boon
{
	namespace UBData
	{
		struct Camera
		{
			glm::mat4 ViewProjection;
            glm::vec4 Eye{};
		};

		struct Object
		{
			glm::mat4 World;
			int ID;
			int HasNormals;
            int Skinned; // 0 single, 1 skeletal, 2 instanced
            int TextureMask;
			glm::vec4 Tint{ 1.f };
            glm::vec4 Surface{}; // metallic, roughness, PBR enabled, normal scale
            glm::vec4 Emission{};
		};
	}
}
