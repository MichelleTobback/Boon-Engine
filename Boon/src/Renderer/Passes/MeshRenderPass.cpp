#include "Component/SceneComponent.h"
#include "Renderer/Passes/MeshRenderPass.h"
#include "Renderer/Renderer3D.h"
#include "Renderer/MaterialFactory.h"
#include "Renderer/VertexInput.h"
#include "Renderer/Framebuffer.h"
#include "Scene/Scene.h"
#include "Component/TransformComponent.h"
#include "Component/MeshRendererComponent.h"
#include "Component/Light3DComponent.h"
#include "Asset/AssetLibrary.h"
#include <glm/gtc/matrix_transform.hpp>
#include <algorithm>
#include "ShadowViews.h"
#include "Component/PostProcessComponent.h"
#include <chrono>
#include "Renderer/Renderer.h"
#include "Component/SkeletalAnimatorComponent.h"

namespace Boon
{
    namespace
    {
        using ShadowViews::Lighting;

        template<class T>
        const T* Active(Scene& scene)
        {
            auto view = scene.GetRegistry().view<T>();
            for (auto entity : view)
            {
                const auto& component = view.template get<T>(entity);
                if (component.Enabled) return &component;
            }
            return nullptr;
        }

        std::shared_ptr<VertexInput> UnitCube()
        {
            float vertices[] = {
                -.5f,-.5f,-.5f,  .5f,-.5f,-.5f,  .5f,.5f,-.5f,  -.5f,.5f,-.5f,
                -.5f,-.5f, .5f,  .5f,-.5f, .5f,  .5f,.5f, .5f,  -.5f,.5f, .5f
            };
            uint32_t indices[] = {
                0,2,1, 2,0,3,  4,5,6, 6,7,4,  0,5,4, 5,0,1,
                3,6,2, 6,3,7,  0,7,3, 7,0,4,  1,6,5, 6,1,2
            };
            auto input = VertexInput::Create();
            auto buffer = VertexBuffer::Create(vertices, sizeof(vertices));
            buffer->SetLayout({{ShaderDataType::Float3, "a_Position"}});
            input->AddVertexBuffer(buffer);
            input->SetIndexBuffer(IndexBuffer::Create(indices, 36));
            return input;
        }

        void Expand(MeshAsset::Bounds& result, const MeshAsset::Bounds& b, const glm::mat4& world)
        {
            if (b.Min.x > b.Max.x) return;
            const auto center = glm::vec3(world * glm::vec4((b.Min + b.Max) * .5f, 1));
            const auto half = (b.Max - b.Min) * .5f;
            const auto extent = glm::vec3(glm::abs(world[0])*half.x + glm::abs(world[1])*half.y + glm::abs(world[2])*half.z);
            result.Include(center - extent);
            result.Include(center + extent);
        }

        bool Outside(const MeshAsset::Bounds& box, const glm::mat4& planes)
        {
            for (int axis = 0; axis < 3; ++axis)
                for (float sign : {-1.f, 1.f})
                {
                    const auto p = planes[3] + sign * planes[axis];
                    auto support = glm::mix(box.Min, box.Max, glm::greaterThan(glm::vec3(p), glm::vec3(0)));
                    if (glm::dot(glm::vec3(p), support) + p.w < -.0001f) return true;
                }
            return false;
        }

    }

    void MeshRenderPass::Execute(RenderContext& context)
    {
        auto group = context.Scene.GetAllGameObjectsWith<TransformComponent, MeshRendererComponent>();
        const auto* env = Active<EnvironmentComponent>(context.Scene);
        const auto* post = Active<PostProcessComponent>(context.Scene);
        if (group.begin() == group.end() && !env) return;

        auto material = [&](const char* path)
        {
            auto shader = m_Assets.Load<ShaderAsset>(path);
            if (!shader.Get()) return std::shared_ptr<Material>{};
            return MaterialFactory::CreateFromShaderAsset(*shader.Get(), BlendMode::None,
                DepthMode::ReadWrite, CullMode::Back);
        };
        if (!m_Material) m_Material = material("shaders/Mesh.bsl");
        if (!m_Material) return;
        if (!m_Cube) m_Cube = UnitCube();
        if (!m_Lighting) m_Lighting = UniformBuffer::Create<Lighting>(4);

        auto& stats = context.Renderer3D;
        const auto start = std::chrono::steady_clock::now();
        if (float elapsed = Renderer::BeginGpuTimer(); elapsed > 0) stats.GpuMs = elapsed;
        // Prepare transforms, poses and conservative world bounds once, even
        // when a caster participates in multiple atlas views.
        struct Prepared
        {
            MeshRendererComponent* Renderer;
            MeshAsset* Asset;
            GeometryRenderItem3D Item;
            MeshAsset::Bounds World;
            std::vector<GeometryRenderItem3D> Sections;
            bool HasMask = false;
        };
        std::vector<Prepared> objects;
        objects.reserve(group.size_hint());
        for (auto entity : group)
        {
            if (context.EditorVisibility && context.Scene.GetRegistry().get<SceneComponent>(entity)
                .HasFlagInHierarchy(SceneComponent::Hidden)) continue;
            auto [transform, mesh] = group.get<TransformComponent, MeshRendererComponent>(entity);
            if (!mesh.Visible) continue;
            auto* asset = mesh.Mesh.Get();
            auto& object = objects.emplace_back();
            object.Renderer = &mesh;
            object.Asset = asset;
            auto& item = object.Item;
            item.Transform = transform.GetWorld();
            item.HasNormals = asset && asset->HasNormals();
            item.EntityID = static_cast<int>(entity);
            if (asset && asset->IsSkinned())
            {
                auto pose = std::make_shared<std::vector<glm::mat4>>();
                auto* anim = context.Scene.GetRegistry().try_get<SkeletalAnimatorComponent>(entity);
                if (anim) anim->SamplePose(asset->GetSkeleton(), *pose);
                else asset->GetSkeleton().Sample(-1, 0.f, false, *pose);
                item.Palette = std::move(pose);
            }
            if (!stats.Culling) continue;
            if (!asset) Expand(object.World, {glm::vec3(-.5f),glm::vec3(.5f)}, item.Transform);
            else
            {
                const auto& bounds = asset->GetBounds();
                for (size_t j = 0; j < bounds.size(); ++j)
                    Expand(object.World, bounds[j], item.Palette ? item.Transform * (*item.Palette)[j] : item.Transform);
            }
        }

        auto submit = [&](const std::shared_ptr<Material>& passMaterial, const glm::mat4& vp, bool capture = false)
        {
            const auto planes = glm::transpose(vp);
            for (auto& object : objects)
            {
                if (capture && object.Item.Palette) continue;
                if (stats.Culling && Outside(object.World, planes))
                {
                    if (!capture && passMaterial == m_Material) ++stats.Culled;
                    continue;
                }
                auto& item = object.Item;
                auto* asset = object.Asset;
                auto& mesh = *object.Renderer;
                item.VertexInput = asset ? asset->GetVertexInput() : m_Cube;
                item.Material = passMaterial;
                item.Batchable = !item.Palette;
                // Resolve once per visible object across shadow and camera views.
                if (object.Sections.empty())
                {
                    const int filtering = env ? std::clamp(env->Anisotropy,1,16) : 8;
                    auto prepare = [&](MeshSection section, AssetHandle imported)
                    {
                        auto& part = object.Sections.emplace_back(item);
                        part.Material = m_Material;
                        part.FirstIndex = section.FirstIndex;
                        part.IndexCount = section.IndexCount;
                        part.Tint = glm::vec4(mesh.Tint, 1.f);
                        const auto slot = section.MaterialSlot;
                        auto* surface = slot < mesh.MaterialSlots.size()
                            ? AssetRef<MaterialAsset>(mesh.MaterialSlots[slot]).Get() : nullptr;
                        if (!surface) surface = mesh.MaterialOverride.Get();
                        if (!surface) surface = AssetRef<MaterialAsset>(imported).Get();
                        if (surface)
                        {
                            if (auto instance = surface->GetInstance()) part.Material = instance;
                            if (surface->GetPBR())
                            {
                                const auto& p = *surface->GetPBR();
                                part.Tint *= p.BaseColor;
                                part.Surface = {p.Metallic, p.Roughness, 1.f, p.NormalScale};
                                part.Emission = glm::vec4(p.Emissive, p.AlphaCutoff);
                                object.HasMask |= p.AlphaCutoff >= 0;
                            }
                        }
                        if (part.Material != m_Material)
                            part.Batchable &= part.Material->GetPipeline()->GetDescriptor().Blend == BlendMode::None &&
                                part.Material->GetPipeline()->GetShader() == m_Material->GetPipeline()->GetShader();
                        if (auto* overrideMap = mesh.Albedo.Get())
                        {
                            part.Albedo = overrideMap->GetSurfaceInstance(true);
                            part.Albedo->SetAnisotropy(filtering);
                            part.TextureMask |= 1;
                        }
                        for (int i = 0; i < std::size(MaterialAsset::Maps); ++i)
                            if (auto map = part.Material->GetTexture(MaterialAsset::Maps[i]))
                            {
                                map->SetAnisotropy(filtering);
                                part.TextureMask |= 1 << i;
                            }
                    };
                    if (!asset || asset->GetSections().empty()) prepare({0,0,0}, UUID::Null);
                    else for (const auto& section : asset->GetSections())
                        prepare(section, asset->GetMaterialSlots()[section.MaterialSlot].Material);
                }

                // Preserve the single depth draw for entirely opaque meshes.
                if (passMaterial != m_Material && !object.HasMask)
                    stats.SubmitGeometry(item);
                else for (const auto& part : object.Sections)
                {
                    if (passMaterial == m_Material) stats.SubmitGeometry(part);
                    else
                    {
                        auto depth = part;
                        depth.Material = passMaterial;
                        depth.Batchable = false;
                        if (!depth.Albedo) depth.Albedo = part.Material->GetTexture("u_Albedo");
                        stats.SubmitGeometry(depth);
                    }
                }
            }
        };

        auto lights = ShadowViews::Gather(context, env);
        stats.Lights = uint32_t(lights.Info.x);
        if (lights.Info.y > 0)
        {
            if (!m_DepthMaterial) m_DepthMaterial = material("shaders/Shadow.bsl");
            if (m_DepthMaterial)
            {
                const auto size = uint32_t(lights.ShadowParams.z);
                const auto columns = uint32_t(lights.Info.z);
                FramebufferDescriptor desc{};
                desc.Width = columns * size;
                desc.Height = uint32_t(lights.Info.w) * size;
                desc.Attachments = {FramebufferTextureFormat::Depth};
                if (!m_Shadow) m_Shadow = Framebuffer::Create(desc);
                else if (m_Shadow->GetDescriptor().Width != desc.Width || m_Shadow->GetDescriptor().Height != desc.Height)
                    m_Shadow->Resize(desc.Width, desc.Height);
                m_Shadow->Bind();
                m_Shadow->ClearDepthAttachment();
                for (uint32_t tile = 0; tile < uint32_t(lights.Info.y); ++tile)
                {
                    Renderer::SetViewport((tile % columns)*size, (tile / columns)*size, size, size);
                    m_Lighting->SetValue(lights.Matrices[tile]);
                    submit(m_DepthMaterial, lights.Matrices[tile]);
                    stats.End(context);
                    ++stats.ShadowViews;
                }
                m_Output.Bind();
                if (!m_Shadow->BindDepth(6)) lights.Info.y = 0;
            }
            else lights.Info.y = 0;
        }
        m_Lighting->SetValue(lights);
        stats.ShadowDraws = stats.GetDrawCount();
        m_Effects.Begin(context, m_Assets, m_Output, env, post);
        m_Environment.Prepare(context, m_Assets, env, [&](const glm::mat4& vp) {
            submit(m_Material, vp, true);
            stats.End(context);
        });
        m_Effects.BindGeometry(context, m_Output);
        submit(m_Material, context.ViewProjection);
        stats.End(context);
        m_Effects.Resolve(context, m_Output);
        Renderer::EndGpuTimer();
        stats.CpuMs = std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - start).count();
    }
}
