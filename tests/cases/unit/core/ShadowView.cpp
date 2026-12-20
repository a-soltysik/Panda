#include "renderer/ShadowView.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cmath>
#include <cstddef>
#include <glm/ext/matrix_transform.hpp>
#include <glm/ext/vector_float4.hpp>
#include <glm/trigonometric.hpp>
#include <limits>
#include <panda/Error.hpp>
#include <panda/math/Projection.hpp>
#include <panda/rendering/RenderView.hpp>

TEST(ShadowView, IncludesCameraTargetInDirectionalShadowVolume)
{
    auto camera = panda::rendering::RenderCamera {
        .position = {3.0F, 2.5F, 4.0F}
    };
    const auto projection = panda::math::createPerspectiveProjection(glm::radians(50.0F), 4.0F / 3.0F, 0.1F, 100.0F);
    ASSERT_TRUE(projection);
    camera.viewProjection = *projection * glm::lookAtRH(camera.position, glm::vec3 {}, glm::vec3 {0.0F, 1.0F, 0.0F});

    const auto lightView =
        panda::core::vulkan::renderer::createDirectionalShadowView(camera, panda::rendering::DirectionalLight {});
    ASSERT_TRUE(lightView);
    const auto target = *lightView * glm::vec4 {0.0F, 0.0F, 0.0F, 1.0F};
    ASSERT_NE(target.w, 0.0F);
    const auto projected = glm::vec3 {target} / target.w;
    EXPECT_LE(std::abs(projected.x), 1.0F);
    EXPECT_LE(std::abs(projected.y), 1.0F);
    EXPECT_GE(projected.z, 0.0F);
    EXPECT_LE(projected.z, 1.0F);
}

TEST(ShadowView, RejectsDirectionlessLight)
{
    auto light = panda::rendering::DirectionalLight {};
    light.direction = {};
    const auto result =
        panda::core::vulkan::renderer::createDirectionalShadowView(panda::rendering::RenderCamera {}, light);
    ASSERT_FALSE(result);
    EXPECT_EQ(result.error().code, panda::ErrorCode::InvalidArgument);
}

TEST(ShadowView, RejectsNonFiniteLightDirection)
{
    auto light = panda::rendering::DirectionalLight {};
    light.direction = {std::numeric_limits<float>::infinity(), 0.0F, 0.0F};

    const auto result =
        panda::core::vulkan::renderer::createDirectionalShadowView(panda::rendering::RenderCamera {}, light);

    ASSERT_FALSE(result);
    EXPECT_EQ(result.error().code, panda::ErrorCode::InvalidArgument);
}

TEST(ShadowView, RejectsCameraWithoutForwardDirection)
{
    const auto result =
        panda::core::vulkan::renderer::createDirectionalShadowView(panda::rendering::RenderCamera {},
                                                                   panda::rendering::DirectionalLight {});

    ASSERT_FALSE(result);
    EXPECT_EQ(result.error().code, panda::ErrorCode::InvalidArgument);
}

TEST(ShadowView, RejectsCameraWithSingularViewProjection)
{
    auto camera = panda::rendering::RenderCamera {};
    camera.viewProjection = glm::mat4 {0.0F};

    const auto result =
        panda::core::vulkan::renderer::createDirectionalShadowView(camera, panda::rendering::DirectionalLight {});

    ASSERT_FALSE(result);
    EXPECT_EQ(result.error().code, panda::ErrorCode::InvalidArgument);
}

TEST(ShadowView, HandlesLightParallelToWorldUp)
{
    auto camera = panda::rendering::RenderCamera {
        .position = {3.0F, 2.5F, 4.0F}
    };
    const auto projection = panda::math::createPerspectiveProjection(glm::radians(50.0F), 4.0F / 3.0F, 0.1F, 100.0F);
    ASSERT_TRUE(projection);
    camera.viewProjection = *projection * glm::lookAtRH(camera.position, glm::vec3 {}, glm::vec3 {0.0F, 1.0F, 0.0F});
    auto light = panda::rendering::DirectionalLight {};
    light.direction = {0.0F, -1.0F, 0.0F};

    const auto result = panda::core::vulkan::renderer::createDirectionalShadowView(camera, light);

    EXPECT_TRUE(result);
}

TEST(ShadowView, AcceptsLargeOrthographicCamera)
{
    auto camera = panda::rendering::RenderCamera {};
    const auto projection = panda::math::createOrthographicProjection(1000.0F, 1.0F, 0.1F, 1000.0F);
    ASSERT_TRUE(projection);
    camera.viewProjection = *projection;
    EXPECT_TRUE(
        panda::core::vulkan::renderer::createDirectionalShadowView(camera, panda::rendering::DirectionalLight {}));
}

TEST(ShadowView, SpotViewCoversItsOuterCone)
{
    static constexpr auto light = panda::rendering::SpotLight {
        .position = {2.0F,                3.0F,                                         4.0F        },
        .direction = {0.0F,                0.0F,                                         -1.0F       },
        .settings = {.rangeMeters = 8.0F, .outerConeAngleRadians = glm::radians(35.0F), .shadow = {}}
    };

    const auto view = panda::core::vulkan::renderer::createSpotShadowView(light);

    ASSERT_TRUE(view);
    static constexpr auto distance = light.settings.rangeMeters * 0.5F;
    const auto coneEdge =
        light.position + glm::vec3 {distance * std::tan(light.settings.outerConeAngleRadians), 0.0F, -distance};
    const auto projected = *view * glm::vec4 {coneEdge, 1.0F};
    ASSERT_NE(projected.w, 0.0F);
    EXPECT_NEAR(projected.x / projected.w, 1.0F, 1.0e-5F);
    EXPECT_NEAR(projected.y / projected.w, 0.0F, 1.0e-5F);
    EXPECT_GE(projected.z / projected.w, 0.0F);
    EXPECT_LE(projected.z / projected.w, 1.0F);
}

TEST(ShadowView, PointViewsFaceAllSixCubeDirections)
{
    static constexpr auto light = panda::rendering::PointLight {
        .position = {2.0F, 3.0F, 4.0F},
        .settings = {.rangeMeters = 8.0F, .shadow = {}}
    };
    static constexpr auto directions = std::array {
        glm::vec3 {1.0F,  0.0F,  0.0F },
        glm::vec3 {-1.0F, 0.0F,  0.0F },
        glm::vec3 {0.0F,  1.0F,  0.0F },
        glm::vec3 {0.0F,  -1.0F, 0.0F },
        glm::vec3 {0.0F,  0.0F,  1.0F },
        glm::vec3 {0.0F,  0.0F,  -1.0F}
    };

    const auto views = panda::core::vulkan::renderer::createPointShadowViews(light);

    ASSERT_TRUE(views);
    for (auto index = std::size_t {}; index < views->size(); ++index)
    {
        const auto point = light.position + directions.at(index) * (light.settings.rangeMeters * 0.5F);
        const auto projected = views->at(index) * glm::vec4 {point, 1.0F};
        ASSERT_NE(projected.w, 0.0F);
        EXPECT_NEAR(projected.x / projected.w, 0.0F, 1.0e-5F);
        EXPECT_NEAR(projected.y / projected.w, 0.0F, 1.0e-5F);
        EXPECT_GE(projected.z / projected.w, 0.0F);
        EXPECT_LE(projected.z / projected.w, 1.0F);
    }
}

TEST(ShadowView, RejectsInvalidLocalShadowViews)
{
    auto spot = panda::rendering::SpotLight {
        .settings = {.rangeMeters = 8.0F, .shadow = {}}
    };
    spot.direction = {};
    EXPECT_FALSE(panda::core::vulkan::renderer::createSpotShadowView(spot));
    spot.direction = {0.0F, 0.0F, -1.0F};
    spot.settings.rangeMeters = 0.0F;
    EXPECT_FALSE(panda::core::vulkan::renderer::createSpotShadowView(spot));

    auto point = panda::rendering::PointLight {
        .settings = {.rangeMeters = 8.0F, .shadow = {}}
    };
    point.position.x = std::numeric_limits<float>::infinity();
    EXPECT_FALSE(panda::core::vulkan::renderer::createPointShadowViews(point));
    point.position = {};
    point.settings.rangeMeters = 0.0F;
    EXPECT_FALSE(panda::core::vulkan::renderer::createPointShadowViews(point));
}
