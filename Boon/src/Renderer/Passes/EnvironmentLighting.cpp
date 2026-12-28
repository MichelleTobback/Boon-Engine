#include "Renderer/Passes/EnvironmentLighting.h"
#include "Renderer/Renderer.h"
#include "Renderer/RenderContext.h"
#include "Renderer/Renderer3D.h"
#include "Renderer/MaterialFactory.h"
#include "Renderer/Framebuffer.h"
#include "Renderer/UBData.h"
#include "Renderer/VertexInput.h"
#include "Scene/Scene.h"
#include "Component/TransformComponent.h"
#include "Component/EnvironmentComponent.h"
#include "Component/ReflectionProbeComponent.h"
#include "Asset/AssetLibrary.h"
#include <glm/gtc/matrix_transform.hpp>
#include <algorithm>

namespace Boon
{
    namespace
    {
        struct Parameters
        {
            glm::vec4 Flags{}; // sky, probe count, capturing, reserved
            glm::vec4 Center[2]{}; // w = intensity
            glm::vec4 Half[2]{}; // w = blend width
            glm::vec4 Diffuse{};
        };

        std::shared_ptr<Framebuffer> Target(uint32_t side, bool depth = false)
        {
            FramebufferDescriptor desc{};
            desc.Width = desc.Height = side;
            if (depth) desc.Attachments = {FramebufferTextureFormat::RGBA16F, FramebufferTextureFormat::Depth};
            else desc.Attachments = {FramebufferTextureFormat::RGBA16F};
            return Framebuffer::Create(desc);
        }
    }

    void EnvironmentLighting::Draw(int mode, float roughness)
    {
        m_Filter->SetValue(glm::vec4(float(mode),roughness,0,0));
        m_Material->Bind();
        Renderer::DrawArrays(m_Triangle,3);
        m_Material->Unbind();
    }

    void EnvironmentLighting::Filter(Framebuffer& atlas, bool local)
    {
        atlas.Bind();
        // Six equirectangular levels stacked in descending size. The unused
        // lower-right quadrant holds a cosine-convolved irradiance map.
        for (int level = 0; level < 6; ++level)
        {
            const int width = 512 >> level;
            Renderer::SetViewport(0,512-width,width,width/2);
            Draw(local ? 3 : 1, float(level)/5.f);
        }
        Renderer::SetViewport(256,256,64,32);
        Draw(local ? 4 : 2,1.f);
    }

    void EnvironmentLighting::Prepare(RenderContext& ctx, AssetLibrary& assets, const EnvironmentComponent* env,
                                      const std::function<void(const glm::mat4&)>& drawFace)
    {
        Parameters params;
        if (!m_Parameters) m_Parameters = UniformBuffer::Create<Parameters>(9);
        m_Parameters->SetValue(params);
        auto probes = ctx.Scene.GetAllGameObjectsWith<TransformComponent, ReflectionProbeComponent>();
        auto* sky = env && env->SkyIntensity > 0 ? env->Sky.Get() : nullptr;
        if (!sky && probes.begin() == probes.end())
        {
            m_Probes = {};
            m_Sky.reset();
            m_Source.reset();
            return;
        }

        if (!m_Material)
        {
            auto* shader = assets.Load<ShaderAsset>("shaders/EnvironmentFilter.bsl").Get();
            if (!shader) return;
            m_Material = MaterialFactory::CreateFromShaderAsset(*shader,BlendMode::None,DepthMode::Disabled,CullMode::None);
            if (!m_Material) return;
            float vertices[] = {-1,-1, 3,-1, -1,3};
            m_Triangle = VertexInput::Create();
            auto buffer = VertexBuffer::Create(vertices,sizeof(vertices));
            buffer->SetLayout({{ShaderDataType::Float2,"a_Position"}});
            m_Triangle->AddVertexBuffer(buffer);
            m_Filter = UniformBuffer::Create<glm::vec4>(10);
            m_Lut = Target(128);
            m_Lut->Bind();
            Draw(0,0);
        }

        auto source = sky ? sky->GetSurfaceInstance(true) : nullptr;
        if (source && (m_Source.lock() != source || !m_Sky))
        {
            m_Sky = Target(512);
            source->Bind(5);
            Filter(*m_Sky,false);
            m_Source = source;
            m_Probes = {};
        }
        if (!source && m_Sky)
        {
            m_Source.reset();
            m_Sky.reset();
            m_Probes = {};
        }
        params.Flags.x = m_Sky ? 1.f : 0.f;
        const auto initialDraws = ctx.Renderer3D.GetDrawCount();
        int count = 0;
        for (auto entity : probes)
        {
            auto [transform,probe] = probes.get<TransformComponent,ReflectionProbeComponent>(entity);
            if (!probe.Enabled || probe.Intensity <= 0) continue;
            const auto center = transform.GetWorldPosition();
            auto& cache = m_Probes[count];
            if (!cache.Atlas || cache.SceneID != uint64_t(ctx.Scene.GetID()) || cache.Entity != uint32_t(entity) ||
                cache.Center != center || cache.Revision != probe.Revision)
            {
                if (!m_Camera) m_Camera = UniformBuffer::Create<UBData::Camera>(0);
                // Render directly into linear HDR, bypassing post and recursive reflections.
                Parameters capture;
                capture.Flags = {params.Flags.x,0,1,0};
                m_Parameters->SetValue(capture);
                const glm::vec3 axes[] = {{1,0,0},{-1,0,0},{0,1,0},{0,-1,0},{0,0,1},{0,0,-1}};
                const auto projection = glm::perspective(glm::radians(90.f),1.f,.04f,150.f);
                std::array<std::shared_ptr<Framebuffer>,6> faces;
                for (int i=0; i<6; ++i)
                {
                    faces[i] = Target(128,true);
                    faces[i]->Bind();
                    faces[i]->ClearColorAttachment(0,glm::vec4(0));
                    faces[i]->ClearDepthAttachment();
                    if (m_Sky) m_Sky->BindColor(0,7);
                    m_Lut->BindColor(0,8);
                    auto axis = axes[i];
                    auto up = axis.y != 0 ? glm::vec3(0,0,axis.y) : glm::vec3(0,-1,0);
                    const auto vp = projection * glm::lookAt(center,center+axis,up);
                    m_Camera->SetValue(UBData::Camera{vp,glm::vec4(center,1)});
                    drawFace(vp);
                }
                m_Camera->SetValue(UBData::Camera{ctx.ViewProjection,glm::vec4(ctx.Eye,1)});
                cache = {uint64_t(ctx.Scene.GetID()),uint32_t(entity),center,probe.Revision,Target(512)};
                cache.Atlas->Bind();
                for (int i=0; i<6; ++i) faces[i]->BindColor(0,i);
                Filter(*cache.Atlas,true);
                ++ctx.Renderer3D.ProbeCaptures;
            }
            params.Center[count] = glm::vec4(center,probe.Intensity);
            params.Half[count] = glm::vec4(glm::max(glm::abs(probe.Size)*.5f,glm::vec3(.01f)),
                                           std::max(.001f,probe.BlendDistance));
            params.Diffuse[count] = std::clamp(probe.Diffuse,0.f,1.f);
            if (++count == 2) break;
        }
        for (int i=count;i<2;++i) m_Probes[i] = {};
        ctx.Renderer3D.ProbeDraws = ctx.Renderer3D.GetDrawCount()-initialDraws;
        params.Flags.y = float(count);
        m_Parameters->SetValue(params);
        // BindColor rejects sampling a currently bound render target.
        m_Lut->Unbind();
        if (source) source->Bind(5);
        if (m_Sky) m_Sky->BindColor(0,7);
        m_Lut->BindColor(0,8);
        for (int i=0;i<count;++i) m_Probes[i].Atlas->BindColor(0,9+i);
    }
}
