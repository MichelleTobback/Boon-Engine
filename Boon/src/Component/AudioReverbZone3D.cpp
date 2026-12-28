#include "Component/AudioReverbZone3D.h"
#include <algorithm>

float Boon::AudioReverbZone3D::Weight(const glm::vec3& p) const
{
    const auto d = Size * .5f - glm::abs(p);
    const float edge = std::min({d.x, d.y, d.z});
    if (edge <= 0) return 0;
    return Feather <= 0 ? 1.f : std::min(1.f, edge / Feather);
}
