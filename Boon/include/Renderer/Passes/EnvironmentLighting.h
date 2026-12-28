#pragma once
#include <glm/glm.hpp>
#include <array>
#include <functional>
#include <memory>

namespace Boon
{
    class AssetLibrary;
    class Framebuffer;
    class Material;
    class Texture2D;
    class UniformBuffer;
    class VertexInput;
    struct EnvironmentComponent;
    struct RenderContext;

    // Persistent, per-viewport resources. Both authored skies and captured rooms
    // use the same filtered HDR atlas, sampled through Boon's Texture2D bindings.
    class EnvironmentLighting
    {
    public:
        void Prepare(RenderContext& ctx, AssetLibrary& assets, const EnvironmentComponent* env,
                     const std::function<void(const glm::mat4&)>& drawFace);

    private:
        struct Local
        {
            uint64_t SceneID = 0;
            uint32_t Entity = 0;
            glm::vec3 Center{};
            int Revision = 0;
            std::shared_ptr<Framebuffer> Atlas;
        };
        std::array<Local, 2> m_Probes{};
        std::shared_ptr<Framebuffer> m_Sky, m_Lut;
        std::weak_ptr<Texture2D> m_Source;
        std::shared_ptr<UniformBuffer> m_Parameters, m_Filter, m_Camera;
        std::shared_ptr<Material> m_Material;
        std::shared_ptr<VertexInput> m_Triangle;
        void Draw(int mode, float roughness);
        void Filter(Framebuffer& atlas, bool local);
    };
}
