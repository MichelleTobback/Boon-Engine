#include "Renderer/Canvas2D.h"
#include "Renderer/Framebuffer.h"
#include "Renderer/Renderer2D.h"
#include "Renderer/ShaderCompiler/GLSLReflectionProvider.h"
#include <stb_image.h>
#include <fstream>

namespace Boon
{
    class CanvasResources
    {
    public:
        Renderer2D painter{{}};
        Lighting2D lighting;
        std::shared_ptr<Framebuffer> scene, output;
        std::vector<std::shared_ptr<Texture2D>> pages;
        std::vector<std::shared_ptr<Material>> materials;
        std::vector<QuadRenderItem2D> stream;

        explicit CanvasResources(const Canvas2D& canvas)
        {
            FramebufferDescriptor desc;
            desc.Width = canvas.width;
            desc.Height = canvas.height;
            using F = FramebufferTextureFormat;
            desc.Attachments = {F::RGBA8,F::RED_INTEGER,F::RGBA8};
            scene = Framebuffer::Create(desc);
            desc.Attachments = {F::RGBA8};
            output = Framebuffer::Create(desc);
            for (const auto& program : canvas.programs)
            {
                auto reflection = GLSLReflectionProvider().Reflect(program.vertex,program.fragment);
                PipelineDescriptor pipeline;
                pipeline.Shader = Shader::Create(program.vertex,program.fragment,reflection);
                pipeline.Layout = reflection.VertexLayout;
                pipeline.Cull = CullMode::None;
                pipeline.Depth = DepthMode::Disabled;
                pipeline.Blend = program.blend;
                materials.push_back(std::make_shared<Material>(std::make_shared<Pipeline>(pipeline),reflection.MaterialLayout));
            }
            for (const auto& path : canvas.pages)
            {
                std::ifstream file(path,std::ios::binary);
                std::string bytes{std::istreambuf_iterator<char>(file),{}};
                int w,h,n;
                stbi_set_flip_vertically_on_load_thread(false);
                std::unique_ptr<stbi_uc,decltype(&stbi_image_free)> pixels(
                    stbi_load_from_memory(reinterpret_cast<const stbi_uc*>(bytes.data()),int(bytes.size()),&w,&h,&n,4),stbi_image_free);
                if (!pixels) throw std::runtime_error("Invalid canvas page "+path.string());
                auto page = Texture2D::Create({unsigned(w),unsigned(h)});
                page->SetData(pixels.get(),w*h*4);
                pages.push_back(page);
            }
        }

        void Draw(const std::vector<Canvas2D::Draw>& items)
        {
            stream.clear();
            for (const auto& item : items)
            {
                auto& q = stream.emplace_back(item.quad);
                q.MaterialOverride = materials.at(item.program);
                if (item.page >= 0) q.Texture = pages.at(item.page);
            }
            painter.DrawOrdered(stream);
        }
    };

    void Canvas2D::Render(Framebuffer& destination)
    {
        if (prepare) prepare();
        if (!resources) resources = std::make_shared<CanvasResources>(*this);
        auto& gpu = *resources;
        for (auto& material : gpu.materials)
            for (const auto& [key,value] : parameters)
                material->SetValue(key,value);
        gpu.lighting.Upload(ambient,lights,blockers);
        gpu.lighting.Bind();
        gpu.scene->Bind();
        gpu.scene->ClearColorAttachment(0,{0,0,0,1});
        gpu.scene->ClearAttachment(1,-1);
        gpu.scene->ClearColorAttachment(2,{});
        gpu.Draw(world);
        gpu.output->Bind();
        gpu.scene->BindColor(0,4);
        gpu.scene->BindColor(2,5);
        gpu.output->ClearColorAttachment(0,{0,0,0,1});
        gpu.Draw(final);
        destination.Bind();
        destination.ClearColorAttachment(0,{0,0,0,1});
        destination.ClearAttachment(1,-1);
        destination.ClearDepthAttachment();
        gpu.output->CopyPixelsTo(destination,0);
        gpu.scene->CopyPixelsTo(destination,1);
        destination.Unbind();
    }
}
