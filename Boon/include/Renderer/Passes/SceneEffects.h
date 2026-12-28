#pragma once
#include <memory>
#include <cstdint>
#include <glm/glm.hpp>

namespace Boon
{
    class AssetLibrary;
    class Camera;
    class Framebuffer;
    class VertexInput;
    class Material;
    class UniformBuffer;
    struct RenderContext;
    struct EnvironmentComponent;
    struct PostProcessComponent;

    // Per-viewport targets. Only 3D geometry enters the HDR chain.
    class SceneEffects
    {
    public:
        void Begin(RenderContext& ctx, AssetLibrary& assets, Framebuffer& output,
            const EnvironmentComponent* env, const PostProcessComponent* post);
        void BindGeometry(RenderContext& ctx, Framebuffer& output);
        void Resolve(RenderContext& ctx, Framebuffer& output);

    private:
        bool m_Active = false, m_Fxaa = false, m_Bloom = false;
        std::shared_ptr<Framebuffer> m_HDR, m_Graded, m_Bright, m_Blur;
        std::shared_ptr<VertexInput> m_Triangle;
        std::shared_ptr<Material> m_Composite, m_Antialias, m_Glow;
        std::shared_ptr<Material> m_Indirect;
        std::shared_ptr<Material> m_Volume;
        std::shared_ptr<Framebuffer> m_IndirectResult;
        std::shared_ptr<Framebuffer> m_VolumeResult;
        std::shared_ptr<UniformBuffer> m_Parameters, m_Filter;
        bool m_GI = false, m_Contact = false, m_ExtraGeometry = false;
        bool m_VolumeActive = false;

        // Only scene-linear color is accumulated. Lens and display settings
        // operate on the resolved frame so grading edits take effect immediately.
        struct FilmSettings
        {
            glm::vec4 Lens{}, Style{}, Shadows{1.f}, Highlights{1.f};
        } m_Film;
        std::shared_ptr<Material> m_Temporal;
        std::shared_ptr<Framebuffer> m_Linear, m_History[2];
        std::shared_ptr<UniformBuffer> m_TemporalBuffer, m_FilmBuffer;
        glm::mat4 m_ProjectionView{1.f}, m_PreviousVP{1.f};
        glm::vec3 m_LastEye{}, m_LastForward{};
        glm::vec2 m_Offset{};
        const Camera* m_LastCamera = nullptr;
        uint64_t m_LastScene = 0, m_LastFrame = 0;
        uint32_t m_Samples = 0, m_Write = 0;
        int m_LastDebug = 0;
        float m_LastFov = 0, m_LastNear = 0, m_LastFar = 0;
        bool m_MotionTarget = false, m_SeparateGrade = false;
        void PrepareTemporal(RenderContext& ctx, const PostProcessComponent& post, uint32_t w, uint32_t h);
    };
}
