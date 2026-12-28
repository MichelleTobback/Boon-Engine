#pragma once

#include <Asset/AssetLibrary.h>
#include <Asset/AssetMeta.h>
#include <imgui.h>
#include <unordered_map>
#include <vector>

namespace BoonEditor
{
    // Small, CPU-only thumbnails for asset types which benefit from a visual cue.
    class AssetPreview
    {
    public:
        bool Draw(Boon::AssetLibrary& assets, Boon::AssetHandle handle,
            ImDrawList* draw, ImVec2 min, ImVec2 max);
        void Clear();
        struct Triangle { ImVec2 a, b, c; ImU32 color; float depth; };
        struct Cached { std::vector<Triangle> triangles; std::vector<float> waveform; };
    private:
        int m_Frame = -1, m_Built = 0;
        std::unordered_map<Boon::AssetHandle, Cached> m_Cache;
    };
}
