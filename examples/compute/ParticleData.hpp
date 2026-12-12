#pragma once

#include <array>
#include <cstdint>
#include <glm/ext/vector_float4.hpp>

namespace demo::compute
{
struct ParticleData
{
    glm::vec4 positionAndSize;
    glm::vec4 velocityAndAge;
    glm::vec4 color;
    glm::vec4 initialVelocityAndLife;
};

inline constexpr auto particleCount = std::uint32_t {256};
inline constexpr auto particleWorkgroupSize = std::uint32_t {64};

static_assert(sizeof(ParticleData) == sizeof(glm::vec4) * 4U);

[[nodiscard]] auto createInitialParticles() -> std::array<ParticleData, particleCount>;
}
