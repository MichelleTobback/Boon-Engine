#pragma once

#include "Renderer/RenderPass.h"
#include <memory>
#include "Renderer/Passes/SceneEffects.h"
#include "Renderer/Passes/EnvironmentLighting.h"

namespace Boon
{
	class AssetLibrary;
    class Framebuffer;
    class UniformBuffer;
	class Material;
	class VertexInput;

	class MeshRenderPass final : public RenderPass
	{
	public:
		MeshRenderPass(AssetLibrary& assets, Framebuffer& output) : m_Assets(assets), m_Output(output) {}
		int GetOrder() const override { return -100; }
		RenderPhaseID GetPhase() const override { return RenderPhases::Opaque - 1; }
		void Execute(RenderContext& context) override;

	private:
		AssetLibrary& m_Assets;
        Framebuffer& m_Output;
        SceneEffects m_Effects;
        EnvironmentLighting m_Environment;
        std::shared_ptr<Framebuffer> m_Shadow;
        std::shared_ptr<UniformBuffer> m_Lighting;
        std::shared_ptr<Material> m_DepthMaterial;
		std::shared_ptr<Material> m_Material;
		std::shared_ptr<VertexInput> m_Cube;
	};
}
