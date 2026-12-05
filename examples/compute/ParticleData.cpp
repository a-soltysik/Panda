#include "ParticleData.hpp"

#include <array>
#include <cmath>
#include <cstdint>
#include <glm/ext/vector_float3.hpp>
#include <glm/ext/vector_float4.hpp>
#include <numbers>

namespace demo::compute
{
namespace
{
struct ParticleParameters
{
    float minimumLifetime;
    float initialRadialSpeed;
    float radialSpeedStep;
    std::uint32_t radialSpeedVariationPeriod;
    float initialVerticalSpeed;
    float verticalSpeedStep;
    std::uint32_t verticalSpeedVariationPeriod;
    std::uint32_t lifetimeVariationPeriod;
    float lifetimeVariationStep;
    float gravityAcceleration;
    float gravityDisplacementScale;
    float particleSize;
};

auto createInitialVelocity(std::uint32_t index, const ParticleParameters& parameters) -> glm::vec3
{
    const auto angle = (std::numbers::pi_v<float> + std::numbers::pi_v<float>) *static_cast<float>(index) /
                       static_cast<float>(particleCount);
    const auto speed = parameters.initialRadialSpeed +
                       (static_cast<float>(index % parameters.radialSpeedVariationPeriod) * parameters.radialSpeedStep);
    return {std::cos(angle) * speed,
            parameters.initialVerticalSpeed +
                (static_cast<float>(index % parameters.verticalSpeedVariationPeriod) * parameters.verticalSpeedStep),
            std::sin(angle) * speed};
}

auto createParticleColor(std::uint32_t index) -> glm::vec4
{
    static constexpr auto colors = std::array {
        glm::vec4 {0.98F, 0.28F, 0.24F, 1.0F},
        glm::vec4 {1.0F,  0.76F, 0.2F,  1.0F},
        glm::vec4 {0.22F, 0.82F, 0.58F, 1.0F},
        glm::vec4 {0.36F, 0.58F, 1.0F,  1.0F},
        glm::vec4 {0.82F, 0.4F,  0.94F, 1.0F}
    };
    return colors.at(index % colors.size());
}

auto createInitialParticle(std::uint32_t index, const glm::vec3& burstOrigin) -> ParticleData
{
    constexpr auto parameters = ParticleParameters {.minimumLifetime = 1.5F,
                                                    .initialRadialSpeed = 1.2F,
                                                    .radialSpeedStep = 0.12F,
                                                    .radialSpeedVariationPeriod = 9,
                                                    .initialVerticalSpeed = 3.2F,
                                                    .verticalSpeedStep = 0.1F,
                                                    .verticalSpeedVariationPeriod = 7,
                                                    .lifetimeVariationPeriod = 50,
                                                    .lifetimeVariationStep = 0.02F,
                                                    .gravityAcceleration = 4.8F,
                                                    .gravityDisplacementScale = 0.5F,
                                                    .particleSize = 0.018F};
    const auto initialVelocity = createInitialVelocity(index, parameters);
    const auto age = parameters.minimumLifetime * static_cast<float>(index) / static_cast<float>(particleCount);
    const auto lifetime = parameters.minimumLifetime + (static_cast<float>(index % parameters.lifetimeVariationPeriod) *
                                                        parameters.lifetimeVariationStep);
    const auto gravityDrop = parameters.gravityDisplacementScale * parameters.gravityAcceleration * age * age;
    const auto position = burstOrigin + (initialVelocity * age) - glm::vec3 {0.0F, gravityDrop, 0.0F};
    return {
        .positionAndSize = {position, parameters.particleSize},
        .velocityAndAge = {initialVelocity.x,
                            initialVelocity.y - (parameters.gravityAcceleration * age),
                            initialVelocity.z,
                            age},
        .color = createParticleColor(index),
        .initialVelocityAndLife = {initialVelocity, lifetime}
    };
}
}

auto createInitialParticles() -> std::array<ParticleData, particleCount>
{
    auto particles = std::array<ParticleData, particleCount> {};
    constexpr auto initialParticleHeight = 0.15F;
    const auto burstOrigin = glm::vec3 {0.0F, initialParticleHeight, 0.0F};
    for (auto index = std::uint32_t {}; index < particleCount; ++index)
    {
        particles.at(index) = createInitialParticle(index, burstOrigin);
    }
    return particles;
}
}
