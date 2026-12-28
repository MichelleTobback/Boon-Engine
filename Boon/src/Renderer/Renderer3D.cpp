#include "Renderer/Renderer3D.h"

#include "Renderer/RenderContext.h"
#include "Renderer/Renderer.h"
#include "Renderer/UniformBuffer.h"
#include "Renderer/UBData.h"
#include "Renderer/VertexInput.h"

#include <algorithm>
#include <tuple>
#include "Asset/SkeletalAnimation.h"

namespace Boon
{
	void Renderer3D::Begin(RenderContext&)
	{
		m_GeometryQueue.clear();
	}

	void Renderer3D::End(RenderContext& context)
	{
		Flush(context);
	}

	void Renderer3D::SubmitGeometry(const GeometryRenderItem3D& item)
	{
		m_GeometryQueue.push_back(item);
		++m_SubmittedCount;
	}

    namespace
    {
        struct MotionData
        {
            glm::vec4 Jitter{}; // xy = current NDC offset, z = record this view
            glm::mat4 Previous[128]; // previous clip transforms per instance or bone
        };
    }

    void Renderer3D::BeginMotion(const glm::mat4& previousVP, glm::vec2 jitter)
    {
        if (!HistoryUsed) m_PreviousPoses.clear();
        if (!TemporalActive) return;
        m_RecordMotion = true;
        m_PreviousVP = previousVP;
        if (!m_Motion) m_Motion = UniformBuffer::Create<MotionData>(11);
        m_Motion->SetValue(glm::vec4(jitter,1,0));
    }

    void Renderer3D::EndMotion()
    {
        if (!m_RecordMotion) return;
        m_RecordMotion = false;
        m_PreviousPoses.swap(m_CurrentPoses);
        m_CurrentPoses.clear();
        m_Motion->SetValue(glm::vec4(0));
    }

    void Renderer3D::UploadMotion(size_t first, uint32_t count)
    {
        // A missing transform maps to w=0 so reappearing surfaces reject history.
        glm::mat4 transforms[128];
        size_t used = count;
        for (uint32_t j=0; j<count; ++j)
        {
            const auto& item = m_GeometryQueue[first+j];
            const auto* geometry = item.VertexInput.get();
            m_CurrentPoses.try_emplace(item.EntityID, Pose{item.Transform,geometry,item.Palette});
            const auto it = m_PreviousPoses.find(item.EntityID);
            const Pose* prev = it != m_PreviousPoses.end() && it->second.Geometry == geometry ? &it->second : nullptr;
            if (item.Palette)
            {
                // Skinned submissions never instance. They share the same 128-entry block.
                used = std::min<size_t>(item.Palette->size(),128);
                const bool valid = prev && prev->Bones && prev->Bones->size() == used;
                const auto vp = valid ? m_PreviousVP*prev->World : glm::mat4(0);
                for (size_t b=0; b<used; ++b)
                    transforms[b] = valid ? vp*(*prev->Bones)[b] : glm::mat4(0);
            }
            else transforms[j] = prev && !prev->Bones ? m_PreviousVP*prev->World : glm::mat4(0);
        }
        m_Motion->SetData(transforms,used*sizeof(glm::mat4),offsetof(MotionData,Previous));
    }

    void Renderer3D::Flush(RenderContext& context)
	{
        if (m_GeometryQueue.empty()) return;
        auto key = [](const GeometryRenderItem3D& item) {
            return std::tuple(item.SortLayer, item.SortOrder, item.Material.get(), item.VertexInput.get(),
                item.FirstIndex, item.IndexCount, item.Albedo.get());
        };
        // Sort opaque spans only. Preserve the order of blended and custom draws.
        for (auto begin = m_GeometryQueue.begin(); begin != m_GeometryQueue.end();)
        {
            if (!begin->Batchable) { ++begin; continue; }
            auto end = std::find_if(begin, m_GeometryQueue.end(), [](const auto& i) { return !i.Batchable; });
            std::stable_sort(begin, end, [&](const auto& a, const auto& b) { return key(a) < key(b); });
            begin = end;
        }

        struct Instances
        {
            glm::mat4 Worlds[128];
            glm::vec4 Tints[128];
            glm::ivec4 IDs[128];
        };
        if (!m_Instances) m_Instances = UniformBuffer::Create<Instances>(6);
        m_Instances->Bind();
        if (!m_Motion)
        {
            m_Motion = UniformBuffer::Create<MotionData>(11);
            m_Motion->SetValue(glm::vec4(0));
        }
        m_Motion->Bind();
        if (!m_SkinBuffer)
            m_SkinBuffer = UniformBuffer::Create(SkeletalAnimation::MaxBones * sizeof(glm::mat4), 5);
        m_SkinBuffer->Bind();
        const std::vector<glm::mat4>* uploaded = nullptr;
		for (size_t i = 0; i < m_GeometryQueue.size();)
        {
            const auto& item = m_GeometryQueue[i++];
            uint32_t count = 1;
            if (Instancing && item.Batchable && !item.Palette)
            {
                while (i < m_GeometryQueue.size() && count < 128)
                {
                    const auto& next = m_GeometryQueue[i];
                    if (!next.Batchable || next.Palette || key(item) != key(next)) break;
                    ++count;
                    ++i;
                }
            }
            if (m_RecordMotion) UploadMotion(i-count,count);
            if (count > 1)
            {
                Instances data{};
                for (uint32_t j = 0; j < count; ++j)
                {
                    const auto& instance = m_GeometryQueue[i - count + j];
                    data.Worlds[j] = instance.Transform;
                    data.Tints[j] = instance.Tint;
                    data.IDs[j].x = instance.EntityID;
                }
                m_Instances->SetValue(data);
                Batched += count - 1;
            }
			if (!item.VertexInput || !item.Material)
				continue;

			UBData::Object objectData{};
			objectData.World = item.Transform;
			objectData.ID = item.EntityID;
            objectData.HasNormals = item.HasNormals;
			objectData.Tint = item.Tint;
            objectData.Surface = item.Surface;
            objectData.Emission = item.Emission;
            objectData.TextureMask = item.TextureMask;
            objectData.Skinned = count > 1 ? 2 : int(item.Palette != nullptr);
            if (item.Palette && uploaded != item.Palette.get())
            {
                uploaded = item.Palette.get();
                m_SkinBuffer->SetData(uploaded->data(), uploaded->size() * sizeof(glm::mat4));
            }
			context.ObjectUniformBuffer.SetValue(objectData);

			item.Material->Bind();
            if (item.Albedo) item.Albedo->Bind(0);

			Renderer::DrawIndexed(item.VertexInput, item.IndexCount, item.FirstIndex, count);
			++m_DrawCount;

			item.Material->Unbind();
		}

		m_GeometryQueue.clear();
	}
}
