#pragma once
#include "Renderer/RenderQueue2D.h"
#include "Renderer/Lighting2D.h"
#include <filesystem>
#include <map>
#include <functional>

namespace Boon
{
    class Framebuffer;
    class CanvasResources;

    // Opt in via the scene registry context. Only the renderer creates GPU objects,
    // so a game module can submit ordered quads without owning a graphics context.
    struct Canvas2D
    {
        struct Program { std::string vertex, fragment; BlendMode blend = BlendMode::None; };
        struct Draw { int program, page; QuadRenderItem2D quad; };
        unsigned width = 320, height = 180;
        std::vector<std::filesystem::path> pages;
        std::vector<Program> programs;
        std::map<std::string,glm::vec4> parameters;
        glm::vec3 ambient{1};
        std::vector<Light2D> lights;
        std::vector<Blocker2D> blockers;
        // Final draws see scene colour on unit 4 and emission on 5. UI follows grading.
        std::vector<Draw> world, final;
        // Optional authoring hook, refreshed in viewports where scene time is stopped.
        std::function<void()> prepare;
        void Render(Framebuffer& destination);
        void Invalidate() { resources.reset(); } // after changing programs, pages or size
    private:
        std::shared_ptr<CanvasResources> resources;
    };
}
