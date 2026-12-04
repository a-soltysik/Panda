#pragma once

#include <cstdint>
#include <glm/ext/matrix_float3x3.hpp>
#include <glm/ext/matrix_float4x4.hpp>
#include <glm/ext/quaternion_float.hpp>
#include <glm/ext/vector_float3.hpp>
#include <glm/ext/vector_float4.hpp>

namespace panda::detail
{
[[nodiscard]] constexpr auto radicalInverse(std::uint32_t bits) noexcept -> float
{
    bits = (bits << 16U) | (bits >> 16U);
    bits = ((bits & 0x55555555U) << 1U) | ((bits & 0xAAAAAAAAU) >> 1U);
    bits = ((bits & 0x33333333U) << 2U) | ((bits & 0xCCCCCCCCU) >> 2U);
    bits = ((bits & 0x0F0F0F0FU) << 4U) | ((bits & 0xF0F0F0F0U) >> 4U);
    bits = ((bits & 0x00FF00FFU) << 8U) | ((bits & 0xFF00FF00U) >> 8U);
    return static_cast<float>(bits) * 2.3283064365386963e-10F;
}

[[nodiscard]] auto isFinite(const glm::vec3& value) -> bool;
[[nodiscard]] auto isFinite(const glm::vec4& value) -> bool;
[[nodiscard]] auto isFinite(const glm::quat& value) -> bool;
[[nodiscard]] auto isFinite(const glm::mat3& value) -> bool;
[[nodiscard]] auto isFinite(const glm::mat4& value) -> bool;
[[nodiscard]] auto isRepresentableAsNonzeroFloat(double value) -> bool;
[[nodiscard]] auto linearToSrgb(float value) -> float;
}
