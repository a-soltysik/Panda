#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <glm/common.hpp>
#include <glm/ext/vector_float2.hpp>
#include <glm/ext/vector_float3.hpp>
#include <glm/ext/vector_int2.hpp>
#include <glm/geometric.hpp>
#include <limits>
#include <numbers>
#include <panda/base/Error.hpp>
#include <span>
#include <utility>
#include <vector>

#include "EnvironmentMap.hpp"
#include "Math.hpp"

namespace panda::detail
{
namespace
{
struct EnvironmentMapFaceSettings
{
    std::uint32_t index {};
    std::uint32_t size {};
    std::uint32_t diffuseSampleCount {};
};

auto readTexel(const EquirectangularEnvironmentSource& image, glm::ivec2 position) -> glm::vec3
{
    const auto width = static_cast<int>(image.extent.x);
    const auto height = static_cast<int>(image.extent.y);
    const auto wrappedX = ((position.x % width) + width) % width;
    const auto clampedY = std::clamp(position.y, 0, height - 1);
    const auto offset = ((static_cast<std::size_t>(clampedY) * image.extent.x) + static_cast<std::size_t>(wrappedX)) *
                        environmentMapRgbChannelCount;
    const auto channels = image.rgb.subspan(offset, environmentMapRgbChannelCount);
    return {channels.front(), channels.subspan(1U).front(), channels.subspan(2U).front()};
}

auto sampleEquirectangular(const EquirectangularEnvironmentSource& image, glm::vec3 direction) -> glm::vec3
{
    const auto u = (std::atan2(direction.z, direction.x) / (2.0F * std::numbers::pi_v<float>) ) + 0.5F;
    const auto v = std::acos(std::clamp(direction.y, -1.0F, 1.0F)) / std::numbers::pi_v<float>;
    const auto x = (u * static_cast<float>(image.extent.x)) - 0.5F;
    const auto y = (v * static_cast<float>(image.extent.y)) - 0.5F;
    const auto left = static_cast<int>(std::floor(x));
    const auto top = static_cast<int>(std::floor(y));
    const auto horizontal = x - static_cast<float>(left);
    const auto vertical = y - static_cast<float>(top);
    const auto upper = glm::mix(readTexel(image, {left, top}), readTexel(image, {left + 1, top}), horizontal);
    const auto lower = glm::mix(readTexel(image, {left, top + 1}), readTexel(image, {left + 1, top + 1}), horizontal);
    return glm::mix(upper, lower, vertical);
}

auto integrateDiffuse(const EquirectangularEnvironmentSource& image, glm::vec3 normal, std::uint32_t sampleCount)
    -> glm::vec3
{
    const auto up = std::abs(normal.y) < 0.999F ? glm::vec3 {0.0F, 1.0F, 0.0F} : glm::vec3 {1.0F, 0.0F, 0.0F};
    const auto tangent = glm::normalize(glm::cross(up, normal));
    const auto bitangent = glm::cross(normal, tangent);
    auto irradiance = glm::vec3 {};
    for (auto index = std::uint32_t {}; index < sampleCount; ++index)
    {
        const auto radial = std::sqrt((static_cast<float>(index) + 0.5F) / static_cast<float>(sampleCount));
        const auto angle = 2.0F * std::numbers::pi_v<float> * radicalInverse(index);
        const auto sampleDirection = (tangent * (radial * std::cos(angle))) + (bitangent * (radial * std::sin(angle))) +
                                     (normal * std::sqrt(1.0F - (radial * radial)));
        irradiance += sampleEquirectangular(image, sampleDirection);
    }
    return irradiance * (std::numbers::pi_v<float> / static_cast<float>(sampleCount));
}

auto makeCubeMapFace(const EquirectangularEnvironmentSource& image, EnvironmentMapFaceSettings settings)
    -> std::vector<std::uint16_t>
{
    auto pixels = std::vector<std::uint16_t>(static_cast<std::size_t>(settings.size) * settings.size *
                                             environmentMapRgbaChannelCount);
    for (auto row = std::uint32_t {}; row < settings.size; ++row)
    {
        for (auto column = std::uint32_t {}; column < settings.size; ++column)
        {
            const auto uv = glm::vec2 {(static_cast<float>(column) + 0.5F) / static_cast<float>(settings.size),
                                       (static_cast<float>(row) + 0.5F) / static_cast<float>(settings.size)};
            const auto direction = environmentMapDirectionForFace(settings.index, uv);
            const auto color = settings.diffuseSampleCount == 0
                                   ? sampleEquirectangular(image, direction)
                                   : integrateDiffuse(image, direction, settings.diffuseSampleCount);
            storeEnvironmentRadiance(pixels, (static_cast<std::size_t>(row) * settings.size) + column, color);
        }
    }
    return pixels;
}

auto makeCubeMap(const EquirectangularEnvironmentSource& image,
                 std::uint32_t faceSize,
                 std::uint32_t diffuseSampleCount) -> EnvironmentMapMip
{
    auto map = EnvironmentMapMip {
        .extent = {faceSize, faceSize},
        .faces = {}
    };
    for (auto face = std::uint32_t {}; face < environmentMapFaceCount; ++face)
    {
        map.faces.at(face) =
            makeCubeMapFace(image, {.index = face, .size = faceSize, .diffuseSampleCount = diffuseSampleCount});
    }
    return map;
}

auto validFaceSize(std::uint32_t faceSize) -> bool
{
    const auto size = static_cast<std::size_t>(faceSize);
    return size > 0 && size <= std::numeric_limits<std::size_t>::max() / size / environmentMapRgbaChannelCount;
}

auto validateSizes(EnvironmentMapSizes sizes) -> Result<void>
{
    if (sizes.diffuseSampleCount == 0)
    {
        return std::unexpected {
            makeError(ErrorCode::InvalidArgument, "Environment diffuse sample count must be nonzero")};
    }
    if (!validFaceSize(sizes.skyboxFaceSize) || !validFaceSize(sizes.specularFaceSize) ||
        !validFaceSize(sizes.diffuseFaceSize))
    {
        return std::unexpected {
            makeError(ErrorCode::ResourceExhausted, "Environment map face dimensions are too large")};
    }
    return {};
}

auto validateSource(const EquirectangularEnvironmentSource& source) -> Result<void>
{
    if (source.extent.x < 2U || source.extent.y < 2U ||
        source.extent.x > static_cast<std::uint32_t>(std::numeric_limits<int>::max()) ||
        source.extent.y > static_cast<std::uint32_t>(std::numeric_limits<int>::max()))
    {
        return std::unexpected {makeError(ErrorCode::InvalidArgument, "Environment image dimensions are invalid")};
    }
    const auto width = static_cast<std::size_t>(source.extent.x);
    const auto height = static_cast<std::size_t>(source.extent.y);
    if (height > std::numeric_limits<std::size_t>::max() / width ||
        width * height > std::numeric_limits<std::size_t>::max() / environmentMapRgbChannelCount)
    {
        return std::unexpected {makeError(ErrorCode::ResourceExhausted, "Environment image dimensions are too large")};
    }
    const auto channelCount = width * height * environmentMapRgbChannelCount;
    if (source.rgb.size() != channelCount)
    {
        return std::unexpected {
            makeError(ErrorCode::InvalidArgument, "Environment image data does not match its size")};
    }
    if (!std::ranges::all_of(source.rgb, [](float value) {
            return std::isfinite(value) && value >= 0.0F;
        }))
    {
        return std::unexpected {
            makeError(ErrorCode::InvalidArgument, "Environment radiance must be finite and nonnegative")};
    }
    return {};
}
}

auto projectEquirectangularEnvironmentMap(const EquirectangularEnvironmentSource& source, EnvironmentMapSizes sizes)
    -> Result<EnvironmentMapData>
{
    if (auto valid = validateSource(source); !valid)
    {
        return std::unexpected {std::move(valid.error())};
    }
    if (auto valid = validateSizes(sizes); !valid)
    {
        return std::unexpected {std::move(valid.error())};
    }
    return EnvironmentMapData {
        .skybox = makeCubeMap(source, sizes.skyboxFaceSize, 0),
        .specularSource = makeCubeMap(source, sizes.specularFaceSize, 0),
        .diffuseIrradiance = makeCubeMap(source, sizes.diffuseFaceSize, sizes.diffuseSampleCount)};
}
}
