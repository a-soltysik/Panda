#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <glm/ext/vector_float4.hpp>

namespace demo::compute
{
struct ParticleData
{
    glm::vec4 positionAndSize;
    glm::vec4 velocityAndAge;
    glm::vec4 initialVelocityAndLife;
};

inline constexpr auto particleCount = std::uint32_t {512};
inline constexpr auto particleWorkgroupSize = std::uint32_t {64};

static_assert(alignof(ParticleData) == alignof(glm::vec4));
static_assert(offsetof(ParticleData, positionAndSize) == 0U);
static_assert(offsetof(ParticleData, velocityAndAge) == sizeof(glm::vec4));
static_assert(offsetof(ParticleData, initialVelocityAndLife) ==
              offsetof(ParticleData, velocityAndAge) + sizeof(glm::vec4));
static_assert(sizeof(ParticleData) == offsetof(ParticleData, initialVelocityAndLife) + sizeof(glm::vec4));

[[nodiscard]] auto createInitialParticles() -> std::array<ParticleData, particleCount>;
}
