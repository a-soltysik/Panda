#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>
#include <panda/base/Error.hpp>
#include <span>
#include <vector>

namespace panda::detail
{
inline constexpr auto environmentMapFaceCount = std::uint32_t {6};
inline constexpr auto environmentMapRgbaChannelCount = std::size_t {4};
inline constexpr auto environmentMapRgbChannelCount = std::size_t {3};

struct EnvironmentMapSource
{
    std::uint32_t faceSize {0};
    std::array<std::span<const std::uint16_t>, environmentMapFaceCount> faces;
};

struct EnvironmentMapMip
{
    glm::uvec2 extent {};
    std::array<std::vector<std::uint16_t>, environmentMapFaceCount> faces;
};

struct EquirectangularEnvironmentSource
{
    glm::uvec2 extent {};
    std::span<const float> rgb;
};

struct EnvironmentMapSizes
{
    std::uint32_t skyboxFaceSize {};
    std::uint32_t specularFaceSize {};
    std::uint32_t diffuseFaceSize {};
    std::uint32_t diffuseSampleCount {};
};

struct EnvironmentMapData
{
    EnvironmentMapMip skybox;
    EnvironmentMapMip specularSource;
    EnvironmentMapMip diffuseIrradiance;
};

struct SpecularEnvironmentMipChain
{
    std::vector<EnvironmentMapMip> levels;
};

[[nodiscard]] auto validateEnvironmentFace(std::span<const std::uint16_t> face, std::uint32_t faceSize) -> Result<void>;
[[nodiscard]] auto projectEquirectangularEnvironmentMap(const EquirectangularEnvironmentSource& source,
                                                        EnvironmentMapSizes sizes) -> Result<EnvironmentMapData>;
[[nodiscard]] auto prefilterSpecularEnvironmentMap(const EnvironmentMapSource& source, std::uint32_t samplesPerTexel)
    -> Result<SpecularEnvironmentMipChain>;
[[nodiscard]] auto environmentMapDirectionForFace(std::uint32_t face, glm::vec2 uv) -> glm::vec3;
[[nodiscard]] auto environmentMapRadicalInverse(std::uint32_t index) -> float;
void storeEnvironmentRadiance(std::vector<std::uint16_t>& pixels, std::size_t pixel, glm::vec3 color);
}
