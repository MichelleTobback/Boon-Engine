#include "Assets/AssetPreview.h"
#include <Asset/MaterialAsset.h>
#include <Asset/MeshAsset.h>
#include <Asset/AudioAsset.h>
#include <algorithm>
#include <cmath>

using namespace Boon;
namespace BoonEditor
{
    namespace
    {
        void BuildMesh(const MeshAsset& mesh, AssetPreview::Cached& out)
        {
            const auto& p = mesh.GetPositions();
            const auto& indices = mesh.GetIndices();
            if (p.size() < 9 || indices.size() < 3) return;
            const auto vertex = [&](size_t i) { return glm::vec3(p[i*3], p[i*3+1], p[i*3+2]); };
            auto lo = vertex(0), hi = lo;
            for (size_t i = 1; i < p.size()/3; ++i)
            {
                lo = glm::min(lo, vertex(i));
                hi = glm::max(hi, vertex(i));
            }
            const auto center = (lo + hi) * .5f;
            const float scale = .98f / std::max(.0001f, glm::length(hi - lo));
            const glm::vec3 right(.866f, 0, -.5f), up(-.171f,.94f,-.296f);
            const auto front = glm::cross(right, up);
            const auto project = [&](glm::vec3 v) {
                v = (v - center) * scale;
                return ImVec2(.5f + glm::dot(v,right), .5f - glm::dot(v,up));
            };
            const size_t count = indices.size()/3, samples = std::min<size_t>(count, 384);
            for (size_t i = 0; i < samples; ++i)
            {
                const auto k = 3 * (i * count / samples);
                if (std::max({indices[k], indices[k+1], indices[k+2]}) >= p.size()/3) continue;
                auto a = vertex(indices[k]), b = vertex(indices[k+1]), c = vertex(indices[k+2]);
                auto normal = glm::cross(b-a,c-a);
                if (glm::length(normal) < 1e-10f) continue;
                float light = .44f + .56f * std::abs(glm::dot(glm::normalize(normal), glm::vec3(.3f,.8f,.5f)));
                auto color = ImGui::ColorConvertFloat4ToU32({.57f*light,.81f*light,light,1.f});
                out.triangles.push_back({project(a),project(b),project(c),color,glm::dot(a+b+c,front)});
            }
            std::sort(out.triangles.begin(),out.triangles.end(),[](auto& a,auto& b){ return a.depth < b.depth; });
        }
    }

    void AssetPreview::Clear() { m_Cache.clear(); }

    bool AssetPreview::Draw(AssetLibrary& assets, AssetHandle handle, ImDrawList* draw, ImVec2 min, ImVec2 max)
    {
        const auto* meta = assets.GetMeta(handle);
        if (!draw || !meta) return false;
        const float w = max.x - min.x, h = max.y - min.y;
        auto type = meta->type;
        if (type == AssetType::Prefab)
        {
            for (auto dependency : meta->dependencies)
                if (auto* dep = assets.GetMeta(dependency); dep && dep->type == AssetType::Mesh)
                {
                    handle = dependency;
                    type = AssetType::Mesh;
                    break;
                }
        }
        if (type == AssetType::Material)
        {
            auto* material = assets.Resolve<MaterialAsset>(handle);
            if (!material) return false;
            const auto color = material->GetPBR().value_or(MaterialAsset::PBRParameters{}).BaseColor;
            auto tint = ImGui::ColorConvertFloat4ToU32({color.r,color.g,color.b,1.f});
            for (const auto& map : material->GetTextures())
                if (map.Name == MaterialAsset::Maps[0])
                    if (auto* tex = assets.Resolve<Texture2DAsset>(map.TextureHandle); tex && tex->GetInstance())
                    {
                        draw->AddImageRounded(tex->GetInstance()->GetRendererID(),min,max,{0,0},{1,1},tint,w*.14f);
                        return true;
                    }
            draw->AddRectFilled(min, max, tint, w*.14f);
            draw->AddRect(min, max, IM_COL32(255,255,255,96), w*.14f);
            return true;
        }
        if (type != AssetType::Mesh && type != AssetType::Audio) return false;
        if (m_Frame != ImGui::GetFrameCount()) { m_Frame = ImGui::GetFrameCount(); m_Built = 0; }
        if (!m_Cache.contains(handle))
        {
            if (m_Built >= 3) return false;
            ++m_Built;
            if (m_Cache.size() >= 256) m_Cache.erase(m_Cache.begin());
            auto& cache = m_Cache[handle];
            if (type == AssetType::Mesh)
            {
                if (auto* mesh = assets.Resolve<MeshAsset>(handle)) BuildMesh(*mesh, cache);
            }
            else if (auto* audio = assets.Resolve<AudioAsset>(handle); audio && audio->GetClip())
            {
                const auto& samples = *audio->GetClip();
                for (size_t i = 0; i < 32; ++i)
                {
                    float peak = 0;
                    for (size_t j = i*samples.size()/32; j < (i+1)*samples.size()/32; ++j)
                        peak = std::max(peak, std::abs(samples[j]));
                    cache.waveform.push_back(peak);
                }
            }
        }
        const auto& cache = m_Cache.at(handle);
        auto pixel = [&](ImVec2 p) { return ImVec2(min.x + w*p.x, min.y + h*p.y); };
        for (const auto& t : cache.triangles)
            draw->AddTriangleFilled(pixel(t.a),pixel(t.b),pixel(t.c),t.color);
        for (size_t i=0; i<cache.waveform.size(); ++i)
        {
            const float x = min.x + (i+.5f)*w/cache.waveform.size(), y = min.y+h*.5f;
            const float dy = std::max(.55f,cache.waveform[i]*h*.48f);
            draw->AddLine({x,y-dy},{x,y+dy},IM_COL32(100,210,150,255),std::max(1.f,w/40.f));
        }
        return !cache.triangles.empty() || !cache.waveform.empty();
    }
}
