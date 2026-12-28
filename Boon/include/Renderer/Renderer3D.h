#pragma once

#include "Renderer/Material.h"

#include <glm/glm.hpp>

#include <memory>
#include <vector>
#include <unordered_map>

namespace Boon
{
	class VertexInput;
    class UniformBuffer;
	struct RenderContext;

	struct GeometryRenderItem3D
	{
		glm::mat4 Transform{ 1.0f };
		glm::vec4 Tint{ 1.0f };
        glm::vec4 Surface{}, Emission{};
        int TextureMask = 0;
        uint32_t FirstIndex = 0, IndexCount = 0;
        std::shared_ptr<const std::vector<glm::mat4>> Palette;
        std::shared_ptr<Texture2D> Albedo;
        bool HasNormals = false;
        bool Batchable = false;

		std::shared_ptr<VertexInput> VertexInput = nullptr;
		std::shared_ptr<Material> Material = nullptr;

		int EntityID = -1;

		int SortLayer = 0;
		float SortOrder = 0.0f;
	};

	class Renderer3D final
	{
	public:
		Renderer3D() = default;
		~Renderer3D() = default;

		void Begin(RenderContext& context);
		void End(RenderContext& context);

		void SubmitGeometry(const GeometryRenderItem3D& item);
		uint32_t GetSubmittedCount() const { return m_SubmittedCount; }
		uint32_t GetDrawCount() const { return m_DrawCount; }
		void ResetStatistics()
        {
            m_SubmittedCount = m_DrawCount = Culled = Batched = ProbeCaptures = ProbeDraws = 0;
            ShadowDraws = PostDraws = ShadowViews = Lights = IndirectDraws = VolumeDraws = 0;
            VolumeWidth = VolumeHeight = VolumeSteps = VolumeCount = 0;
            CpuMs = 0;
            TemporalActive = HistoryUsed = false;
            TemporalSamples = 0;
        }
        uint32_t Culled = 0, Batched = 0, ShadowDraws = 0, PostDraws = 0;
        uint32_t IndirectDraws = 0, VolumeDraws = 0, VolumeWidth = 0, VolumeHeight = 0, VolumeSteps = 0, VolumeCount = 0;
        // Only the main camera flush may advance motion history.
        void BeginMotion(const glm::mat4& previousVP, glm::vec2 jitter);
        void EndMotion();

        bool TemporalActive = false, HistoryUsed = false;
        uint32_t TemporalSamples = 0;
        bool Culling = true, Instancing = true;
        float CpuMs = 0, GpuMs = 0;
        int DebugView = 0;
        uint32_t ShadowViews = 0, Lights = 0, ProbeCaptures = 0, ProbeDraws = 0;

	private:
		void Flush(RenderContext& context);

	private:
		std::shared_ptr<UniformBuffer> m_SkinBuffer, m_Instances;
        struct Pose
        {
            glm::mat4 World;
            const VertexInput* Geometry;
            std::shared_ptr<const std::vector<glm::mat4>> Bones;
        };
        std::unordered_map<int,Pose> m_PreviousPoses, m_CurrentPoses;
        std::shared_ptr<UniformBuffer> m_Motion;
        glm::mat4 m_PreviousVP{1.f};
        bool m_RecordMotion = false;
        void UploadMotion(size_t first, uint32_t count);

        std::vector<GeometryRenderItem3D> m_GeometryQueue;
		uint32_t m_SubmittedCount = 0;
		uint32_t m_DrawCount = 0;
	};
}
