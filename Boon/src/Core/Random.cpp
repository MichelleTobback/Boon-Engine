#include "Core/Random.h"

#include <random>
#include <cfloat>

namespace Boon
{
	static std::random_device s_RandomDevice{};

	static std::mt19937_64& GetRandomEngine64()
	{
		static std::mt19937_64 sRandomEngine(s_RandomDevice());
		return sRandomEngine;
	}
	static std::mt19937& GetRandomEngine()
	{
		static std::mt19937 sRandomEngine(s_RandomDevice());
		return sRandomEngine;
	}
}

uint64_t Boon::Random::GetRandomUint64()
{
	std::uniform_int_distribution<uint64_t> sUniformDist{};

	return sUniformDist(GetRandomEngine64());
}

int Boon::Random::GetRandomInt()
{
	return GetRandomIntInRange(INT32_MIN, INT32_MAX);
}

int Boon::Random::GetRandomIntInRange(int min, int max)
{
	std::uniform_int_distribution<int> sUniformDist(min, max);

	return sUniformDist(GetRandomEngine());
}

float Boon::Random::GetRandomFloat()
{
	std::uniform_real_distribution<float> dist(0.0f, 1.0f);
	return dist(GetRandomEngine());
}

float Boon::Random::GetRandomFloatInRange(float min, float max)
{
	if (min == max)
		return min;

	return std::lerp(min, max, GetRandomFloat());
}

glm::vec2 Boon::Random::GetRandomVec2InRange(const glm::vec2& min, const glm::vec2& max)
{
	return
	{
		GetRandomFloatInRange(min.x, max.x),
		GetRandomFloatInRange(min.y, max.y)
	};
}

glm::vec3 Boon::Random::GetRandomVec3InRange(const glm::vec3& min, const glm::vec3& max)
{
	return
	{
		GetRandomFloatInRange(min.x, max.x),
		GetRandomFloatInRange(min.y, max.y),
		GetRandomFloatInRange(min.z, max.z)
	};
}

glm::vec4 Boon::Random::GetRandomVec4InRange(const glm::vec4& min, const glm::vec4& max)
{
	return
	{
		GetRandomFloatInRange(min.x, max.x),
		GetRandomFloatInRange(min.y, max.y),
		GetRandomFloatInRange(min.z, max.z),
		GetRandomFloatInRange(min.w, max.w)

	};
}

glm::vec4 Boon::Random::GetRandomColorInRange(const glm::vec4& min, const glm::vec4& max)
{
	if (min == max)
		return min;

	return glm::mix(min, max, GetRandomFloat());
}


