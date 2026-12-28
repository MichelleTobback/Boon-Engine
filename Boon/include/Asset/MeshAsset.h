#pragma once

#include "Asset/Asset.h"
#include "Asset/SkeletalAnimation.h"
#include "Asset/AssetMeta.h"
#include "Asset/AssetSerializer.h"
#include "Core/Memory/Buffer.h"
#include "Renderer/VertexInput.h"
#include "Renderer/VertexBufferLayout.h"
#include "Renderer/VertexBuffer.h"
#include "Renderer/IndexBuffer.h"
#include <glm/glm.hpp>
#include <memory>
#include <vector>
#include <cmath>
#include <algorithm>
#include <limits>

namespace Boon
{
    struct MeshSection
    {
        uint32_t FirstIndex, IndexCount, MaterialSlot;
    };

    struct MeshMaterialSlot
    {
        std::string Name;
        AssetHandle Material{0};
    };

    class MeshAsset final : public Asset
    {
    public:
        explicit MeshAsset(AssetHandle handle) : Asset(handle) {}

        std::shared_ptr<VertexInput> GetVertexInput()
        {
            if (!m_Runtime)
            {
                m_Runtime = VertexInput::Create();
                std::shared_ptr<VertexBuffer> vertices;
                if (!HasNormals() && !HasUVs() && !HasTangents() && !IsSkinned())
                {
                    vertices = VertexBuffer::Create(m_Positions.data(), static_cast<uint32_t>(m_Positions.size() * sizeof(float)));
                    vertices->SetLayout({ {ShaderDataType::Float3, "a_Position"} });
                }
                else
                {
                    const size_t count = m_Positions.size() / 3;
                    const size_t stride = IsSkinned() ? 20 : 12;
                    std::vector<float> stream(count * stride);
                    for (size_t i = 0; i < count; ++i)
                    {
                        float* dst = stream.data() + i * stride;
                        std::copy_n(m_Positions.data() + i * 3, 3, dst);
                        if (HasNormals()) std::copy_n(m_Normals.data() + i * 3, 3, dst + 3);
                        if (HasUVs()) std::copy_n(m_UVs.data() + i * 2, 2, dst + 6);
                        if (HasTangents()) std::copy_n(m_Tangents.data() + i * 4, 4, dst + 8);
                        if (IsSkinned())
                        {
                            std::copy_n(&m_Skeleton.Joints[i].x, 4, dst + 12);
                            std::copy_n(&m_Skeleton.Weights[i].x, 4, dst + 16);
                        }
                    }
                    vertices = VertexBuffer::Create(stream.data(), static_cast<uint32_t>(stream.size() * sizeof(float)));
                    std::vector<VertexBufferLayout::Element> layout{
                        {ShaderDataType::Float3, "a_Position"}, {ShaderDataType::Float3, "a_Normal"},
                        {ShaderDataType::Float2, "a_TexCoord"}, {ShaderDataType::Float4, "a_Tangent"}
                    };
                    if (IsSkinned())
                    {
                        layout.emplace_back(ShaderDataType::Float4, "a_Joints");
                        layout.emplace_back(ShaderDataType::Float4, "a_Weights");
                    }
                    vertices->SetLayout(layout);
                }
                m_Runtime->AddVertexBuffer(vertices);
                auto indices = IndexBuffer::Create(m_Indices.data(),
                    static_cast<uint32_t>(m_Indices.size()));
                m_Runtime->SetIndexBuffer(indices);
            }
            return m_Runtime;
        }
        std::shared_ptr<VertexInput> GetInstance() { return GetVertexInput(); }
        const std::vector<float>& GetPositions() const { return m_Positions; }
        const std::vector<uint32_t>& GetIndices() const { return m_Indices; }
        uint32_t GetIndexCount() const { return static_cast<uint32_t>(m_Indices.size()); }
        bool HasNormals() const { return m_Normals.size() == m_Positions.size() && !m_Normals.empty(); }
        bool HasUVs() const { return m_UVs.size() == (m_Positions.size()/3)*2 && !m_UVs.empty(); }
        bool HasTangents() const { return m_Tangents.size() == (m_Positions.size()/3)*4 && !m_Tangents.empty(); }

        // Local AABB of all vertices influenced by each joint. The union after
        // skinning conservatively contains every normalized linear blend.
        struct Bounds
        {
            glm::vec3 Min{std::numeric_limits<float>::max()}, Max{std::numeric_limits<float>::lowest()};
            void Include(glm::vec3 p) { Min = glm::min(Min, p); Max = glm::max(Max, p); }
        };
        const std::vector<Bounds>& GetBounds() const
        {
            if (m_Bounds.empty())
            {
                m_Bounds.resize(IsSkinned() ? m_Skeleton.Bones.size() : 1);
                for (size_t i = 0; i < m_Positions.size()/3; ++i)
                {
                    glm::vec3 p(m_Positions[i*3], m_Positions[i*3+1], m_Positions[i*3+2]);
                    if (!IsSkinned()) m_Bounds[0].Include(p);
                    else for (int j = 0; j < 4; ++j)
                        if (m_Skeleton.Weights[i][j] > 0) m_Bounds[size_t(m_Skeleton.Joints[i][j])].Include(p);
                }
            }
            return m_Bounds;
        }

        const std::vector<MeshSection>& GetSections() const { return m_Sections; }
        const std::vector<MeshMaterialSlot>& GetMaterialSlots() const { return m_MaterialSlots; }
        const SkeletalAnimation& GetSkeleton() const { return m_Skeleton; }
        bool IsSkinned() const { return !m_Skeleton.Bones.empty(); }

    private:
        mutable std::vector<Bounds> m_Bounds;
        std::vector<MeshSection> m_Sections;
        std::vector<MeshMaterialSlot> m_MaterialSlots;
        SkeletalAnimation m_Skeleton;
        std::vector<float> m_Positions;
        std::vector<uint32_t> m_Indices;
        std::vector<float> m_Normals, m_UVs, m_Tangents;
        std::shared_ptr<VertexInput> m_Runtime;
        friend struct AssetSerializer<MeshAsset>;
        friend class MeshImporter;
    };

    template<> struct AssetTraits<MeshAsset> { static constexpr AssetType Type = AssetType::Mesh; static constexpr const char* Name = "Mesh"; };
    template<> struct AssetSerializer<MeshAsset>
    {
        // A position-only payload ends after the indices. Additional streams
        // have a versioned tag followed by a mask and tightly packed floats.
        static constexpr uint32_t AttributesV1 = 0x3154414Du;
        enum Channel : uint32_t { Normal = 1, UV = 2, Tangent = 4, Sections = 8, Skin = 16 };

        static MeshAsset* Load(Buffer& buffer, const AssetMeta& meta)
        {
            if (buffer.Size() < sizeof(uint32_t) * 2) return nullptr;
            size_t cursor = 0;
            const size_t count = buffer.Read<uint32_t>(cursor);
            const uint32_t indexCount = buffer.Read<uint32_t>(cursor);
            if (!count || count > 10000000u || !indexCount || indexCount % 3 || indexCount > 30000000u)
                return nullptr;
            auto asset = std::make_unique<MeshAsset>(meta.uuid);
            auto read = [&](std::vector<float>& data, size_t width) {
                const size_t bytes = count * width * sizeof(float);
                if (buffer.Size() - cursor < bytes) return false;
                data.resize(count * width);
                buffer.ReadRaw(data.data(), bytes, cursor);
                return std::all_of(data.begin(), data.end(), [](float v) { return std::isfinite(v); });
            };
            if (!read(asset->m_Positions, 3) || buffer.Size() - cursor < indexCount * sizeof(uint32_t))
                return nullptr;
            asset->m_Indices.resize(indexCount);
            buffer.ReadRaw(asset->m_Indices.data(), indexCount * sizeof(uint32_t), cursor);
            for (auto index : asset->m_Indices) if (index >= count) return nullptr;
            if (buffer.Size() == cursor) return asset.release();
            if (buffer.Size() - cursor < 2 * sizeof(uint32_t) || buffer.Read<uint32_t>(cursor) != AttributesV1)
                return nullptr;
            const uint32_t flags = buffer.Read<uint32_t>(cursor);
            if (flags & ~(Normal | UV | Tangent | Sections | Skin)) return nullptr;
            if ((flags & Normal) && !read(asset->m_Normals, 3)) return nullptr;
            if ((flags & UV) && !read(asset->m_UVs, 2)) return nullptr;
            if ((flags & Tangent) && !read(asset->m_Tangents, 4)) return nullptr;
            if (flags & Sections)
            {
                if (buffer.Size() - cursor < 8) return nullptr;
                const auto slots = buffer.Read<uint32_t>(cursor);
                const auto sections = buffer.Read<uint32_t>(cursor);
                if (!slots || slots > 4096 || !sections || sections > 65536) return nullptr;
                for (uint32_t i = 0; i < slots; ++i)
                {
                    if (buffer.Size() - cursor < 4) return nullptr;
                    size_t probe = cursor;
                    const auto length = buffer.Read<uint32_t>(probe);
                    if (length > 4096 || buffer.Size() - probe < length + sizeof(AssetHandle)) return nullptr;
                    asset->m_MaterialSlots.push_back({buffer.ReadString(cursor), buffer.Read<AssetHandle>(cursor)});
                }
                if (buffer.Size() - cursor < sections * sizeof(MeshSection)) return nullptr;
                uint32_t next = 0;
                for (uint32_t i = 0; i < sections; ++i)
                {
                    auto section = buffer.Read<MeshSection>(cursor);
                    if (section.MaterialSlot >= slots || section.FirstIndex != next || !section.IndexCount ||
                        section.IndexCount % 3 || section.IndexCount > indexCount - next) return nullptr;
                    asset->m_Sections.push_back(section);
                    next += section.IndexCount;
                }
                if (next != indexCount) return nullptr;
            }
            if ((flags & Skin) && !asset->m_Skeleton.Read(buffer, cursor, count)) return nullptr;
            return cursor == buffer.Size() ? asset.release() : nullptr;
        }

        static Buffer Serialize(MeshAsset* asset)
        {
            Buffer out;
            out.Write(static_cast<uint32_t>(asset->m_Positions.size() / 3));
            out.Write(static_cast<uint32_t>(asset->m_Indices.size()));
            out.WriteRaw(asset->m_Positions.data(), asset->m_Positions.size() * sizeof(float));
            out.WriteRaw(asset->m_Indices.data(), asset->m_Indices.size() * sizeof(uint32_t));
            const uint32_t flags = (asset->HasNormals() ? Normal : 0u) |
                (asset->HasUVs() ? UV : 0u) | (asset->HasTangents() ? Tangent : 0u) |
                (asset->m_Sections.empty() ? 0u : Sections) | (asset->IsSkinned() ? Skin : 0u);
            if (flags)
            {
                out.Write(AttributesV1);
                out.Write(flags);
                if (flags & Normal) out.WriteRaw(asset->m_Normals.data(), asset->m_Normals.size() * sizeof(float));
                if (flags & UV) out.WriteRaw(asset->m_UVs.data(), asset->m_UVs.size() * sizeof(float));
                if (flags & Tangent) out.WriteRaw(asset->m_Tangents.data(), asset->m_Tangents.size() * sizeof(float));
                if (flags & Sections)
                {
                    out.Write(static_cast<uint32_t>(asset->m_MaterialSlots.size()));
                    out.Write(static_cast<uint32_t>(asset->m_Sections.size()));
                    for (const auto& slot : asset->m_MaterialSlots)
                    {
                        out.WriteString(slot.Name);
                        out.Write(slot.Material);
                    }
                    for (const auto& section : asset->m_Sections) out.Write(section);
                }
                if (flags & Skin) asset->m_Skeleton.Write(out);
            }
            return out;
        }
    };
}
