#pragma once
#include "Renderer/RendererTypes.h"
#include <glm/glm.hpp>
#include <cstdint>

namespace Boon
{
	class Scene;
	class Renderer2D;
	class Renderer3D;
	class UniformBuffer;
	class Camera;

	struct RenderContext
	{
		Scene& Scene;
		Renderer2D& Renderer2D;
		Renderer3D& Renderer3D;
		UniformBuffer& ObjectUniformBuffer;
		RenderPhaseID CurrentPhase = 0;
        glm::mat4 ViewProjection{1.f};
        glm::vec3 Eye{}, Forward{0,0,-1};
        float Near = .1f, Far = 100.f;
        uint64_t FrameNumber = 0;
        bool EditorVisibility = false;
        const Camera* ActiveCamera = nullptr;
        UniformBuffer* CameraBuffer = nullptr;
	};
}
