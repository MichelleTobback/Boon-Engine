#include "Renderer/Passes/SceneEffects.h"
#include "Renderer/Renderer3D.h"
#include "Renderer/RenderContext.h"
#include "Renderer/Framebuffer.h"
#include "Renderer/MaterialFactory.h"
#include "Renderer/UniformBuffer.h"
#include "Renderer/UBData.h"
#include "Renderer/Camera.h"
#include "Renderer/VertexInput.h"
#include "Component/EnvironmentComponent.h"
#include "Component/FogVolumeComponent.h"
#include "Component/TransformComponent.h"
#include "Scene/Scene.h"
#include <glm/gtc/matrix_transform.hpp>
#include "Component/PostProcessComponent.h"
#include "Asset/AssetLibrary.h"
#include <algorithm>

namespace Boon
{
    namespace
    {
        struct Parameters
        {
            glm::mat4 InverseVP{1};
            glm::vec4 Eye{}, Sky{}, Fog{}, Height{}, Tone{0,1,1,0}, Tint{1}, Effects{}, Flags{}, Bounce{};
            glm::mat4 ProjectionView{1};
            glm::vec4 Volume{}; // phase, jitter, maximum distance, local volume count
            glm::mat4 WorldToBox[4]{};
            glm::vec4 BoxColor[4]{};
            glm::vec4 BoxEdge{};
        };

        // A unit box in local space supports arbitrary translation, rotation and scale.
        int GatherVolumes(Scene& scene, Parameters& p)
        {
            auto boxes = scene.GetAllGameObjectsWith<TransformComponent,FogVolumeComponent>();
            int count = 0;
            for (auto entity : boxes)
            {
                auto [transform,box] = boxes.get<TransformComponent,FogVolumeComponent>(entity);
                if (!box.Enabled || box.Density <= 0.f) continue;
                const auto world = glm::scale(transform.GetWorld(),glm::abs(box.Size)*.5f);
                if (std::abs(glm::determinant(world)) < 1.e-9f) continue;
                p.WorldToBox[count] = glm::inverse(world);
                p.BoxColor[count] = glm::vec4(glm::max(box.Color,glm::vec3(0)),std::min(box.Density,10.f));
                p.BoxEdge[count] = std::clamp(box.Feather,0.f,1.f);
                if (++count == 4) break;
            }
            return count;
        }

        void EnsureTarget(std::shared_ptr<Framebuffer>& target, uint32_t width, uint32_t height,
            FramebufferTextureFormat format, bool geometry = false, bool extra = false, bool motion = false)
        {
            if (!target)
            {
                FramebufferDescriptor desc{};
                desc.Width = width;
                desc.Height = height;
                if (motion)
                    desc.Attachments = {format,FramebufferTextureFormat::RED_INTEGER,FramebufferTextureFormat::RGBA8,
                        FramebufferTextureFormat::RGBA16F,FramebufferTextureFormat::RGBA16F,FramebufferTextureFormat::Depth};
                else if (geometry && extra)
                    desc.Attachments = {format,FramebufferTextureFormat::RED_INTEGER,FramebufferTextureFormat::RGBA8,
                        FramebufferTextureFormat::RGBA16F,FramebufferTextureFormat::Depth};
                else if (geometry) desc.Attachments = {format,FramebufferTextureFormat::RED_INTEGER,FramebufferTextureFormat::Depth};
                else desc.Attachments = {format};
                target = Framebuffer::Create(desc);
            }
            else if (target->GetDescriptor().Width != width || target->GetDescriptor().Height != height)
                target->Resize(width,height);
        }
    }

    void SceneEffects::PrepareTemporal(RenderContext& ctx, const PostProcessComponent& post, uint32_t w, uint32_t h)
    {
        auto& stats = ctx.Renderer3D;
        const auto* camera = ctx.ActiveCamera;
        const uint64_t scene = uint64_t(ctx.Scene.GetID());
        const bool sameSize = m_History[0] && m_History[0]->GetDescriptor().Width == w &&
            m_History[0]->GetDescriptor().Height == h;
        stats.HistoryUsed = sameSize && m_LastFrame+1 == ctx.FrameNumber && m_LastScene == scene &&
            m_LastCamera == camera && m_LastDebug == stats.DebugView && m_LastFov == camera->GetFov() &&
            m_LastNear == ctx.Near && m_LastFar == ctx.Far && glm::distance(m_LastEye,ctx.Eye) < 1.5f &&
            glm::dot(m_LastForward,ctx.Forward) > .85f;
        if (!stats.HistoryUsed) m_Samples = 0;
        // Eight centred Halton (2,3) offsets in pixel space. Never perturb shadow
        // fitting, probe cameras, editor tools or later 2D passes.
        static const glm::vec2 sequence[] = {
            {.5f,1.f/3}, {.25f,2.f/3}, {.75f,1.f/9}, {.125f,4.f/9},
            {.625f,7.f/9}, {.375f,2.f/9}, {.875f,5.f/9}, {.0625f,8.f/9}
        };
        m_Offset = 2.f*(sequence[m_Samples%8]-glm::vec2(.4453125f,.5f))/glm::vec2(w,h);
        glm::mat4 shift(1.f);
        shift[3][0] = m_Offset.x;
        shift[3][1] = m_Offset.y;
        m_ProjectionView = shift*ctx.ViewProjection;
        for (auto& target : m_History) EnsureTarget(target,w,h,FramebufferTextureFormat::RGBA16F);
        struct TemporalSettings { glm::vec4 Params, Jitter; };
        if (!m_TemporalBuffer) m_TemporalBuffer = UniformBuffer::Create<TemporalSettings>(12);
        stats.TemporalSamples = ++m_Samples;
        const float blend = std::min(std::clamp(post.HistoryWeight,0.f,.97f),1.f-1.f/m_Samples);
        m_TemporalBuffer->SetValue(TemporalSettings{
            {stats.HistoryUsed ? 1.f : 0.f,blend,float(stats.DebugView),0},
            glm::vec4(m_Offset*glm::vec2(w,h)*.5f,0,0)});
        m_LastScene = scene;
        m_LastCamera = camera;
        m_LastFrame = ctx.FrameNumber;
        m_LastDebug = stats.DebugView;
        m_LastFov = camera->GetFov();
        m_LastNear = ctx.Near;
        m_LastFar = ctx.Far;
        m_LastEye = ctx.Eye;
        m_LastForward = ctx.Forward;
    }

    void SceneEffects::Begin(RenderContext& ctx, AssetLibrary& assets, Framebuffer& output,
        const EnvironmentComponent* env, const PostProcessComponent* post)
    {
        Parameters p;
        auto& stats = ctx.Renderer3D;
        m_Active = env || post || stats.DebugView;
        if (!m_Parameters) m_Parameters = UniformBuffer::Create<Parameters>(7);
        if (!m_Active)
        {
            m_History[0].reset();
            m_History[1].reset();
            m_Linear.reset();
            m_HDR.reset();
            m_Parameters->SetValue(p);
            return;
        }

        auto load = [&](std::shared_ptr<Material>& material, const char* name) {
            if (material) return;
            if (auto* shader = assets.Load<ShaderAsset>(name).Get())
                material = MaterialFactory::CreateFromShaderAsset(*shader, BlendMode::None, DepthMode::Disabled, CullMode::None);
        };
        load(m_Composite,"shaders/Composite.bsl");
        if (!m_Composite) { m_Active = false; m_Parameters->SetValue(p); return; }
        if (!m_Triangle)
        {
            float vertices[] = {-1,-1, 3,-1, -1,3};
            m_Triangle = VertexInput::Create();
            auto buffer = VertexBuffer::Create(vertices,sizeof(vertices));
            buffer->SetLayout({{ShaderDataType::Float2,"a_Position"}});
            m_Triangle->AddVertexBuffer(buffer);
        }
        const auto w = output.GetDescriptor().Width, h = output.GetDescriptor().Height;
        const bool temporalDebug = stats.DebugView == 15 || stats.DebugView == 16;
        m_ProjectionView = ctx.ViewProjection;
        m_Offset = glm::vec2(0);
        m_Film = FilmSettings{};
        if (!m_FilmBuffer) m_FilmBuffer = UniformBuffer::Create<FilmSettings>(13);
        if (post && (!stats.DebugView || temporalDebug))
        {
#if !defined(BOON_PLATFORM_WEB) && !defined(BOON_PLATFORM_ANDROID)
            if ((post->TAA || temporalDebug) && ctx.ActiveCamera && ctx.CameraBuffer &&
                ctx.ActiveCamera->GetProjectionType() == Camera::ProjectionType::Perspective)
            {
                load(m_Temporal,"shaders/Temporal.bsl");
                stats.TemporalActive = bool(m_Temporal);
                if (stats.TemporalActive) PrepareTemporal(ctx,*post,w,h);
            }
#endif
            m_Film.Lens = {std::max(.1f,post->FocusDistance),std::max(0.f,post->FocusRange),
                           std::clamp(post->DepthOfField,0.f,12.f),std::clamp(post->Sharpen,0.f,1.f)};
            m_Film.Style = {std::clamp(post->Vignette,0.f,1.f),std::clamp(post->Grain,0.f,.1f),
                            std::clamp(post->Warmth,-1.f,1.f),0.f};
            m_Film.Shadows = glm::vec4(post->ShadowTint,float(ctx.FrameNumber%1024));
            m_Film.Highlights = glm::vec4(post->HighlightTint,1);
        }
        m_SeparateGrade = stats.TemporalActive || m_Film.Lens.z > 0 || m_Film.Lens.w > 0;
        if (m_SeparateGrade) EnsureTarget(m_Linear,w,h,FramebufferTextureFormat::RGBA16F);
        else m_Linear.reset();
        if (!stats.TemporalActive)
        {
            m_History[0].reset();
            m_History[1].reset();
        }
        m_Fxaa = post && post->FXAA && !stats.DebugView && !stats.TemporalActive;
        m_Bloom = post && post->Bloom > 0 && (!stats.DebugView || stats.DebugView == 9);
        m_GI = env && env->IndirectStrength > 0.f && (!stats.DebugView || stats.DebugView == 11);
        m_Contact = env && env->ContactStrength > 0.f && (!stats.DebugView || stats.DebugView == 12);
        const bool showVolume = env && (!stats.DebugView || stats.DebugView == 13 || stats.DebugView == 14);
        const int count = showVolume ? GatherVolumes(ctx.Scene,p) : 0;
        const bool needsVolume = showVolume && (env->FogDensity > 0.f || count > 0);
        if (needsVolume) load(m_Volume,"shaders/Volume.bsl");
        m_VolumeActive = needsVolume && m_Volume;
        if (m_VolumeActive)
        {
            stats.VolumeWidth = env->VolumeHalfResolution ? (w+1)/2 : w;
            stats.VolumeHeight = env->VolumeHalfResolution ? (h+1)/2 : h;
            stats.VolumeSteps = uint32_t(std::clamp(env->VolumeSteps,1,64));
            stats.VolumeCount = count;
            EnsureTarget(m_VolumeResult,stats.VolumeWidth,stats.VolumeHeight,FramebufferTextureFormat::RGBA16F);
            p.Volume = {std::clamp(env->PhaseAnisotropy,-.85f,.85f),std::clamp(env->VolumeJitter,0.f,1.f),
                        std::max(0.f,env->VolumeDistance),float(count)};
        }
        const bool extra = m_GI || m_Contact;
        if (extra != m_ExtraGeometry || m_MotionTarget != stats.TemporalActive)
        {
            m_HDR.reset();
            m_ExtraGeometry = extra;
            m_MotionTarget = stats.TemporalActive;
        }
        EnsureTarget(m_HDR,w,h,FramebufferTextureFormat::RGBA16F,true,extra,m_MotionTarget);
        if (m_GI)
        {
            load(m_Indirect,"shaders/Indirect.bsl");
            m_GI = bool(m_Indirect);
            EnsureTarget(m_IndirectResult,(w + 1) / 2,(h + 1) / 2,FramebufferTextureFormat::RGBA16F);
        }
        if (m_Fxaa)
        {
            load(m_Antialias,"shaders/Antialias.bsl");
            m_Fxaa = bool(m_Antialias);
            EnsureTarget(m_Graded,w,h,FramebufferTextureFormat::RGBA8);
        }
        if (m_Bloom)
        {
            load(m_Glow,"shaders/Bloom.bsl");
            m_Bloom = bool(m_Glow);
            if (!m_Filter) m_Filter = UniformBuffer::Create<glm::vec4>(8);
            for (auto* target : {&m_Bright,&m_Blur})
                EnsureTarget(*target,std::max(1u,w/2),std::max(1u,h/2),FramebufferTextureFormat::RGBA16F);
        }

        p.InverseVP = glm::inverse(m_ProjectionView);
        p.ProjectionView = m_ProjectionView;
        p.Eye = glm::vec4(ctx.Eye,ctx.Far);
        p.Flags = {1.f,float(stats.DebugView),m_VolumeActive ? (env->VolumeHalfResolution ? 2.f : 1.f) : 0.f,0};
        if (env)
        {
            if (auto* source = env->Sky.Get())
            {
                source->GetSurfaceInstance(true)->Bind(5);
                p.Sky = glm::vec4(env->SkyTint,env->SkyIntensity);
            }
            p.Fog = glm::vec4(env->FogColor,std::max(0.f,env->FogDensity));
            p.Height = {env->FogHeight,std::max(0.f,env->HeightFalloff),std::clamp(env->Scattering,0.f,1.f),float(stats.VolumeSteps)};
            p.Bounce = {m_GI ? std::clamp(env->IndirectStrength,0.f,4.f) : 0.f,
                std::clamp(env->IndirectRadius,.1f,5.f),
                m_Contact ? std::clamp(env->ContactStrength,0.f,1.f) : 0.f,
                std::clamp(env->ContactLength,.01f,1.f)};
        }
        if (post)
        {
            p.Tone = {post->Exposure,post->Contrast,post->Saturation,post->ToneMap ? 1.f : 0.f};
            p.Tint = glm::vec4(post->Tint,1);
            p.Effects = {m_Bloom ? post->Bloom : 0.f,post->BloomThreshold,post->Occlusion,post->OcclusionRadius};
        }
        m_Parameters->SetValue(p);
        m_HDR->Bind();
        m_HDR->ClearColorAttachment(0,{0,0,0,1});
        m_HDR->ClearAttachment(1,-1);
        if (m_ExtraGeometry)
        {
            m_HDR->ClearColorAttachment(2,{0,0,0,0});
            m_HDR->ClearColorAttachment(3,{0,0,0,0});
        }
        if (m_MotionTarget) m_HDR->ClearColorAttachment(4,{0,0,0,0});
        m_HDR->ClearDepthAttachment();
    }

    void SceneEffects::BindGeometry(RenderContext& ctx, Framebuffer& output)
    {
        (m_Active ? *m_HDR : output).Bind();
        if (ctx.Renderer3D.TemporalActive)
            ctx.CameraBuffer->SetValue(UBData::Camera{m_ProjectionView,glm::vec4(ctx.Eye,1)});
        ctx.Renderer3D.BeginMotion(m_PreviousVP,m_Offset);
    }

    void SceneEffects::Resolve(RenderContext& ctx, Framebuffer& output)
    {
        ctx.Renderer3D.EndMotion();
        if (!m_Active) return;
        if (ctx.Renderer3D.TemporalActive)
        {
            m_PreviousVP = ctx.ViewProjection;
            ctx.CameraBuffer->SetValue(UBData::Camera{ctx.ViewProjection,glm::vec4(ctx.Eye,1)});
        }
        auto draw = [&](Material& material) {
            material.Bind();
            Renderer::DrawArrays(m_Triangle,3);
            ++ctx.Renderer3D.PostDraws;
            material.Unbind();
        };
        if (m_GI)
        {
            m_IndirectResult->Bind();
            m_HDR->BindColor(0,0);
            m_HDR->BindDepth(1);
            m_HDR->BindColor(2,3);
            m_HDR->BindColor(3,4);
            draw(*m_Indirect);
            ++ctx.Renderer3D.IndirectDraws;
        }
        if (m_VolumeActive)
        {
            m_VolumeResult->Bind();
            m_HDR->BindDepth(1);
            draw(*m_Volume);
            ++ctx.Renderer3D.VolumeDraws;
        }
        if (m_Bloom)
        {
            m_Bright->Bind();
            m_HDR->BindColor(0,0);
            m_Filter->SetValue(glm::vec4(1,0,1,0));
            draw(*m_Glow);
            m_Blur->Bind();
            m_Bright->BindColor(0,0);
            m_Filter->SetValue(glm::vec4(0,1,0,0));
            draw(*m_Glow);
        }
        auto& display = m_Fxaa ? *m_Graded : output;
        (m_SeparateGrade ? *m_Linear : display).Bind();
        m_Film.Style.w = m_SeparateGrade ? 1.f : 0.f;
        m_FilmBuffer->SetValue(m_Film);
        m_HDR->BindColor(0,0);
        m_HDR->BindDepth(1);
        if (m_ExtraGeometry)
        {
            m_HDR->BindColor(2,3);
            m_HDR->BindColor(3,4);
        }
        if (m_Bloom) m_Blur->BindColor(0,2);
        if (m_GI) m_IndirectResult->BindColor(0,7);
        if (m_VolumeActive) m_VolumeResult->BindColor(0,8);
        draw(*m_Composite);
        if (m_SeparateGrade)
        {
            auto* resolved = m_Linear.get();
            if (ctx.Renderer3D.TemporalActive)
            {
                auto& history = m_History[m_Write];
                history->Bind();
                m_Linear->BindColor(0,0);
                m_HDR->BindColor(4,1);
                m_History[1-m_Write]->BindColor(0,2);
                draw(*m_Temporal);
                resolved = history.get();
                m_Write = 1-m_Write;
            }
            display.Bind();
            resolved->BindColor(0,0);
            m_HDR->BindDepth(1);
            m_Film.Style.w = 2.f;
            m_FilmBuffer->SetValue(m_Film);
            draw(*m_Composite);
        }
        if (m_Fxaa)
        {
            output.Bind();
            m_Graded->BindColor(0,0);
            draw(*m_Antialias);
        }
        // Never filter picking IDs or depth. Later sprite passes use the original depth.
        m_HDR->CopyDepthAndIDTo(output);
    }
}
