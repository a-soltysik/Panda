#include "ParticleData.hpp"

#include <array>
#include <cmath>
#include <cstdint>
#include <glm/ext/vector_float3.hpp>
#include <glm/gtc/constants.hpp>

namespace demo::compute
{
auto createInitialParticles() -> std::array<ParticleData, particleCount>
{
    constexpr auto radialSpeed = 1.2F;
    constexpr auto verticalSpeed = 3.2F;
    constexpr auto gravityAcceleration = 4.8F;
    constexpr auto particleSize = 0.008F;
    constexpr auto launchHeight = 0.15F;
    constexpr auto lifetime = (2.0F * verticalSpeed) / gravityAcceleration;
    constexpr auto goldenRatioConjugate = 0.61803398875F;
    const auto burstOrigin = glm::vec3 {0.0F, launchHeight, 0.0F};
    auto particles = std::array<ParticleData, particleCount> {};
    for (auto index = std::uint32_t {}; index < particleCount; ++index)
    {
        const auto indexFraction = static_cast<float>(index) / static_cast<float>(particleCount);
        const auto angle = glm::two_pi<float>() * indexFraction;
        const auto initialVelocity =
            glm::vec3 {std::cos(angle) * radialSpeed, verticalSpeed, std::sin(angle) * radialSpeed};
        const auto ageFraction = std::fmod(static_cast<float>(index) * goldenRatioConjugate, 1.0F);
        const auto age = lifetime * ageFraction;
        const auto gravityDrop = 0.5F * gravityAcceleration * age * age;
        const auto position = burstOrigin + (initialVelocity * age) - glm::vec3 {0.0F, gravityDrop, 0.0F};
        particles.at(index) = {
            .positionAndSize = {position, particleSize},
            .velocityAndAge = {initialVelocity.x,
                                initialVelocity.y - (gravityAcceleration * age),
                                initialVelocity.z,
                                age},
            .initialVelocityAndLife = {initialVelocity, lifetime}
        };
    }
    return particles;
}
}
