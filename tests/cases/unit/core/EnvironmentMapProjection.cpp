#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <glm/gtc/packing.hpp>
#include <limits>
#include <numbers>
#include <panda/base/Error.hpp>
#include <span>
#include <vector>

#include "EnvironmentMap.hpp"

namespace
{
auto makeConstantEnvironment() -> std::vector<float>
{
    static constexpr auto pixel = std::array {1.00390625F, 0.50390625F, 0.25390625F};
    auto rgb = std::vector<float>(4U * pixel.size());
    for (auto index = std::size_t {}; index < 4U; ++index)
    {
        std::ranges::copy(pixel, rgb.begin() + static_cast<std::ptrdiff_t>(index * pixel.size()));
    }
    return rgb;
}

void expectConstantRadiance(const panda::detail::EnvironmentMapMip& mip,
                            const std::array<float, 3>& expected,
                            float tolerance = 0.001F)
{
    for (const auto& face : mip.faces)
    {
        for (auto offset = std::size_t {}; offset < face.size(); offset += 4U)
        {
            EXPECT_NEAR(glm::unpackHalf1x16(face.at(offset)), expected.at(0), tolerance);
            EXPECT_NEAR(glm::unpackHalf1x16(face.at(offset + 1U)), expected.at(1), tolerance);
            EXPECT_NEAR(glm::unpackHalf1x16(face.at(offset + 2U)), expected.at(2), tolerance);
            EXPECT_FLOAT_EQ(glm::unpackHalf1x16(face.at(offset + 3U)), 1.0F);
        }
    }
}
}

TEST(EnvironmentMapProjection, ProjectsRadianceAndComputesDiffuseIrradiance)
{
    static constexpr auto sizes = panda::detail::EnvironmentMapSizes {.skyboxFaceSize = 4,
                                                                      .specularFaceSize = 2,
                                                                      .diffuseFaceSize = 2,
                                                                      .diffuseSampleCount = 32};
    static constexpr auto radiance = std::array<float, 3> {1.00390625F, 0.50390625F, 0.25390625F};
    const auto rgb = makeConstantEnvironment();
    const auto result = panda::detail::projectEquirectangularEnvironmentMap(
        {
            .extent = {2, 2},
            .rgb = std::span<const float> {rgb}
    },
        sizes);

    ASSERT_TRUE(result) << result.error().message;
    EXPECT_EQ(result->skybox.extent, (glm::uvec2 {4, 4}));
    EXPECT_EQ(result->specularSource.extent, (glm::uvec2 {2, 2}));
    EXPECT_EQ(result->diffuseIrradiance.extent, (glm::uvec2 {2, 2}));
    expectConstantRadiance(result->skybox, radiance);
    expectConstantRadiance(result->specularSource, radiance);
    expectConstantRadiance(result->diffuseIrradiance,
                           {std::numbers::pi_v<float> * radiance.at(0),
                            std::numbers::pi_v<float> * radiance.at(1),
                            std::numbers::pi_v<float> * radiance.at(2)},
                           0.004F);
}

TEST(EnvironmentMapProjection, RejectsInvalidRadianceAndOverflowingSizes)
{
    const auto rgb = makeConstantEnvironment();
    static constexpr auto sizes = panda::detail::EnvironmentMapSizes {.skyboxFaceSize = 2,
                                                                      .specularFaceSize = 2,
                                                                      .diffuseFaceSize = 2,
                                                                      .diffuseSampleCount = 16};
    const auto invalidSource = panda::detail::projectEquirectangularEnvironmentMap({}, sizes);
    const auto mismatchedSource = panda::detail::projectEquirectangularEnvironmentMap(
        {
            .extent = {2, 2},
            .rgb = std::span<const float> {rgb}
              .first(3)
    },
        sizes);
    const auto zeroSamples = panda::detail::projectEquirectangularEnvironmentMap(
        {
            .extent = {2, 2},
            .rgb = std::span<const float> {rgb}
    },
        {.skyboxFaceSize = 2, .specularFaceSize = 2, .diffuseFaceSize = 2, .diffuseSampleCount = 0});
    const auto overflowingSize = panda::detail::projectEquirectangularEnvironmentMap(
        {
            .extent = {2, 2},
            .rgb = std::span<const float> {rgb}
    },
        {.skyboxFaceSize = std::numeric_limits<std::uint32_t>::max(),
         .specularFaceSize = 2,
         .diffuseFaceSize = 2,
         .diffuseSampleCount = 16});
    auto invalidRadiance = rgb;
    invalidRadiance.front() = -1.0F;
    const auto negativeRadiance = panda::detail::projectEquirectangularEnvironmentMap(
        {
            .extent = {2, 2},
            .rgb = std::span<const float> {invalidRadiance}
    },
        sizes);

    EXPECT_FALSE(invalidSource);
    EXPECT_EQ(invalidSource.error().code, panda::ErrorCode::InvalidArgument);
    EXPECT_FALSE(mismatchedSource);
    EXPECT_EQ(mismatchedSource.error().code, panda::ErrorCode::InvalidArgument);
    EXPECT_FALSE(zeroSamples);
    EXPECT_EQ(zeroSamples.error().code, panda::ErrorCode::InvalidArgument);
    EXPECT_FALSE(overflowingSize);
    EXPECT_EQ(overflowingSize.error().code, panda::ErrorCode::ResourceExhausted);
    EXPECT_FALSE(negativeRadiance);
    EXPECT_EQ(negativeRadiance.error().code, panda::ErrorCode::InvalidArgument);
}
