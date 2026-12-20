#include "SceneRenderViewBuilder.hpp"

#include <gtest/gtest.h>

#include <cstdint>
#include <glm/ext/quaternion_trigonometric.hpp>
#include <glm/ext/vector_float3.hpp>
#include <glm/gtc/constants.hpp>
#include <glm/gtc/matrix_access.hpp>
#include <limits>
#include <optional>
#include <panda/Error.hpp>
#include <panda/rendering/Camera.hpp>
#include <panda/rendering/RenderView.hpp>
#include <panda/scene/Scene.hpp>

#include "SceneState.hpp"

TEST(SceneRenderViewBuilder, RequiresActiveCamera)
{
    auto scene = panda::scene::detail::SceneState {};
    auto builder = panda::scene::detail::SceneRenderViewBuilder {scene};

    const auto view = builder.build(1.0F);

    ASSERT_FALSE(view);
    EXPECT_EQ(view.error().code, panda::ErrorCode::InvalidArgument);
}

TEST(SceneRenderViewBuilder, BuildsOrthographicCameraAndDefaultsToNoDirectLight)
{
    auto scene = panda::scene::detail::SceneState {};
    const auto camera = scene.createEntity({});
    ASSERT_TRUE(camera);
    ASSERT_TRUE(
        scene.setCamera(*camera,
                        panda::rendering::OrthographicLens {.height = 4.0F, .nearPlane = 0.1F, .farPlane = 100.0F}));
    ASSERT_TRUE(scene.setActiveCamera(*camera));
    auto builder = panda::scene::detail::SceneRenderViewBuilder {scene};

    const auto view = builder.build(2.0F);

    ASSERT_TRUE(view);
    EXPECT_NEAR(glm::column(view->camera.viewProjection, 0).x, 0.25F, 1.0e-6F);
    EXPECT_NEAR(glm::column(view->camera.viewProjection, 1).y, -0.5F, 1.0e-6F);
    EXPECT_TRUE(view->lights.empty());
}

TEST(SceneRenderViewBuilder, CopiesSceneSettingsIntoRenderView)
{
    auto scene = panda::scene::detail::SceneState {};
    const auto camera = scene.createEntity({});
    ASSERT_TRUE(camera);
    ASSERT_TRUE(scene.setCamera(*camera, panda::rendering::PerspectiveLens {}));
    ASSERT_TRUE(scene.setActiveCamera(*camera));
    const auto settings = panda::scene::SceneSettings {
        .ambientColor = {0.2F, 0.3F, 0.4F},
        .ambientIntensity = 0.5F,
        .environmentIntensity = 1.25F,
        .screenSpaceOcclusionEnabled = false,
        .requestedSampleCount = panda::rendering::SampleCount::Two,
        .backgroundColor = {0.6F, 0.7F, 0.8F}
    };
    ASSERT_TRUE(scene.setSettings(settings));
    auto builder = panda::scene::detail::SceneRenderViewBuilder {scene};

    const auto view = builder.build(1.0F);

    ASSERT_TRUE(view);
    EXPECT_EQ(view->requestedSampleCount, settings.requestedSampleCount);
    EXPECT_EQ(view->ambientColor, settings.ambientColor);
    EXPECT_EQ(view->ambientIntensity, settings.ambientIntensity);
    EXPECT_EQ(view->environmentIntensity, settings.environmentIntensity);
    EXPECT_EQ(view->screenSpaceOcclusionEnabled, settings.screenSpaceOcclusionEnabled);
    EXPECT_EQ(view->backgroundColor, settings.backgroundColor);
}

TEST(SceneRenderViewBuilder, RejectsInvalidAspectAndNonuniformCameraPose)
{
    auto scene = panda::scene::detail::SceneState {};
    const auto camera = scene.createEntity({});
    ASSERT_TRUE(camera);
    ASSERT_TRUE(scene.setCamera(*camera, panda::rendering::PerspectiveLens {}));
    ASSERT_TRUE(scene.setActiveCamera(*camera));
    auto builder = panda::scene::detail::SceneRenderViewBuilder {scene};

    const auto invalidAspect = builder.build(0.0F);
    ASSERT_FALSE(invalidAspect);
    EXPECT_EQ(invalidAspect.error().code, panda::ErrorCode::InvalidArgument);

    const auto parent = scene.createEntity({.name = {}, .localTransform = {.scale = {2.0F, 1.0F, 1.0F}}});
    ASSERT_TRUE(parent);
    ASSERT_TRUE(scene.setParent(*camera, *parent, panda::scene::ReparentMode::KeepLocal));
    const auto invalidPose = builder.build(1.0F);
    ASSERT_FALSE(invalidPose);
    EXPECT_EQ(invalidPose.error().code, panda::ErrorCode::InvalidArgument);
}

TEST(SceneRenderViewBuilder, PreservesVisibleDirectionalLightOrder)
{
    auto scene = panda::scene::detail::SceneState {};
    const auto camera = scene.createEntity({});
    ASSERT_TRUE(camera);
    ASSERT_TRUE(scene.setCamera(*camera, panda::rendering::PerspectiveLens {}));
    ASSERT_TRUE(scene.setActiveCamera(*camera));
    const auto parent = scene.createEntity(
        {.name = {},
         .localTransform = {.rotation = glm::angleAxis(glm::half_pi<float>(), glm::vec3 {0.0F, 1.0F, 0.0F})}});
    ASSERT_TRUE(parent);
    const auto firstLight = scene.createEntity({});
    ASSERT_TRUE(firstLight);
    ASSERT_TRUE(
        scene.setLight(*firstLight,
                       panda::rendering::DirectionalLightSettings {.intensity = 2.0F,
                                                                   .shadow = panda::rendering::ShadowSettings {},
                                                                   .shadowCoverageMeters = 42.0F}));
    ASSERT_TRUE(scene.setParent(*firstLight, *parent, panda::scene::ReparentMode::KeepLocal));
    const auto secondLight = scene.createEntity({});
    ASSERT_TRUE(secondLight);
    ASSERT_TRUE(scene.setLight(*secondLight, panda::rendering::DirectionalLightSettings {}));
    ASSERT_TRUE(scene.setVisible(*secondLight, false));
    auto builder = panda::scene::detail::SceneRenderViewBuilder {scene};

    const auto singleLightView = builder.build(1.0F);

    ASSERT_TRUE(singleLightView);
    ASSERT_EQ(singleLightView->lights.size(), 1U);
    const auto& singleLight = std::get<panda::rendering::DirectionalLight>(singleLightView->lights.front());
    EXPECT_NEAR(singleLight.direction.x, -1.0F, 1.0e-5F);
    EXPECT_NEAR(singleLight.direction.z, 0.0F, 1.0e-5F);
    ASSERT_TRUE(singleLight.settings.shadow);
    EXPECT_EQ(singleLight.settings.shadowCoverageMeters, 42.0F);
    ASSERT_TRUE(scene.setVisible(*secondLight, true));
    const auto multipleLightView = builder.build(1.0F);
    ASSERT_TRUE(multipleLightView);
    ASSERT_EQ(multipleLightView->lights.size(), 2U);
    const auto& secondDirectionalLight = std::get<panda::rendering::DirectionalLight>(multipleLightView->lights.back());
    EXPECT_NEAR(secondDirectionalLight.direction.x, 0.0F, 1.0e-5F);
    EXPECT_NEAR(secondDirectionalLight.direction.z, -1.0F, 1.0e-5F);
    ASSERT_TRUE(scene.destroyEntity(*secondLight));
    const auto singleLightViewAfterRemoval = builder.build(1.0F);
    ASSERT_TRUE(singleLightViewAfterRemoval);
    ASSERT_EQ(singleLightViewAfterRemoval->lights.size(), 1U);
}

TEST(SceneRenderViewBuilder, BuildsPointLightFromItsWorldPosition)
{
    auto scene = panda::scene::detail::SceneState {};
    const auto camera = scene.createEntity({});
    ASSERT_TRUE(camera);
    ASSERT_TRUE(scene.setCamera(*camera, panda::rendering::PerspectiveLens {}));
    ASSERT_TRUE(scene.setActiveCamera(*camera));

    const auto point = scene.createEntity({.name = {}, .localTransform = {.position = {1.0F, 2.0F, 3.0F}}});
    ASSERT_TRUE(point);
    ASSERT_TRUE(scene.setLight(*point,
                               panda::rendering::PointLightSettings {
                                   .color = {0.2F, 0.3F, 0.4F},
                                   .intensity = 2.0F,
                                   .rangeMeters = 8.0F,
                                   .shadow = panda::rendering::ShadowSettings {.resolution = 256U}
    }));
    auto builder = panda::scene::detail::SceneRenderViewBuilder {scene};

    const auto view = builder.build(1.0F);

    ASSERT_TRUE(view);
    ASSERT_EQ(view->lights.size(), 1U);
    const auto& pointLight = std::get<panda::rendering::PointLight>(view->lights.front());
    EXPECT_EQ(pointLight.position, (glm::vec3 {1.0F, 2.0F, 3.0F}));
    EXPECT_EQ(pointLight.settings.color, (glm::vec3 {0.2F, 0.3F, 0.4F}));
    EXPECT_EQ(pointLight.settings.intensity, 2.0F);
    EXPECT_EQ(pointLight.settings.rangeMeters, 8.0F);
    EXPECT_EQ(pointLight.settings.shadow.value_or(panda::rendering::ShadowSettings {}).resolution,
              std::optional<std::uint32_t> {256U});
}

TEST(SceneRenderViewBuilder, BuildsSpotLightFromItsWorldPose)
{
    auto scene = panda::scene::detail::SceneState {};
    const auto camera = scene.createEntity({});
    ASSERT_TRUE(camera);
    ASSERT_TRUE(scene.setCamera(*camera, panda::rendering::PerspectiveLens {}));
    ASSERT_TRUE(scene.setActiveCamera(*camera));

    const auto spot = scene.createEntity({
        .name = {},
        .localTransform = {.position = {4.0F, 5.0F, 6.0F},
                 .rotation = glm::angleAxis(glm::half_pi<float>(), glm::vec3 {0.0F, 1.0F, 0.0F})}
    });
    ASSERT_TRUE(spot);
    ASSERT_TRUE(scene.setLight(*spot,
                               panda::rendering::SpotLightSettings {
                                   .color = {0.5F, 0.6F, 0.7F},
                                   .intensity = 3.0F,
                                   .rangeMeters = 12.0F,
                                   .innerConeAngleRadians = 0.2F,
                                   .outerConeAngleRadians = 0.4F,
                                   .shadow = panda::rendering::ShadowSettings {.resolution = 512U}
    }));
    auto builder = panda::scene::detail::SceneRenderViewBuilder {scene};

    const auto view = builder.build(1.0F);

    ASSERT_TRUE(view);
    ASSERT_EQ(view->lights.size(), 1U);
    const auto& spotLight = std::get<panda::rendering::SpotLight>(view->lights.front());
    EXPECT_EQ(spotLight.position, (glm::vec3 {4.0F, 5.0F, 6.0F}));
    EXPECT_NEAR(spotLight.direction.x, -1.0F, 1.0e-5F);
    EXPECT_NEAR(spotLight.direction.z, 0.0F, 1.0e-5F);
    EXPECT_EQ(spotLight.settings.color, (glm::vec3 {0.5F, 0.6F, 0.7F}));
    EXPECT_EQ(spotLight.settings.intensity, 3.0F);
    EXPECT_EQ(spotLight.settings.rangeMeters, 12.0F);
    EXPECT_EQ(spotLight.settings.innerConeAngleRadians, 0.2F);
    EXPECT_EQ(spotLight.settings.outerConeAngleRadians, 0.4F);
    EXPECT_EQ(spotLight.settings.shadow.value_or(panda::rendering::ShadowSettings {}).resolution,
              std::optional<std::uint32_t> {512U});
}

TEST(SceneRenderViewBuilder, RejectsLightWithNonuniformWorldPose)
{
    auto scene = panda::scene::detail::SceneState {};
    const auto camera = scene.createEntity({});
    ASSERT_TRUE(camera);
    ASSERT_TRUE(scene.setCamera(*camera, panda::rendering::PerspectiveLens {}));
    ASSERT_TRUE(scene.setActiveCamera(*camera));
    const auto parent = scene.createEntity({.name = {}, .localTransform = {.scale = {2.0F, 1.0F, 1.0F}}});
    ASSERT_TRUE(parent);
    const auto light = scene.createEntity({});
    ASSERT_TRUE(light);
    ASSERT_TRUE(scene.setLight(*light, panda::rendering::DirectionalLightSettings {}));
    ASSERT_TRUE(scene.setParent(*light, *parent, panda::scene::ReparentMode::KeepLocal));
    auto builder = panda::scene::detail::SceneRenderViewBuilder {scene};

    const auto view = builder.build(1.0F);

    ASSERT_FALSE(view);
    EXPECT_EQ(view.error().code, panda::ErrorCode::InvalidArgument);
}

TEST(SceneRenderViewBuilder, PropagatesUnrepresentableWorldTransform)
{
    static constexpr auto maximumScale = std::numeric_limits<float>::max();
    auto invalidCameraScene = panda::scene::detail::SceneState {};
    const auto cameraParent =
        invalidCameraScene.createEntity({.name = {}, .localTransform = {.scale = glm::vec3 {maximumScale}}});
    ASSERT_TRUE(cameraParent);
    const auto invalidCamera =
        invalidCameraScene.createEntity({.name = {}, .localTransform = {.scale = glm::vec3 {maximumScale}}});
    ASSERT_TRUE(invalidCamera);
    ASSERT_TRUE(invalidCameraScene.setCamera(*invalidCamera, panda::rendering::PerspectiveLens {}));
    ASSERT_TRUE(invalidCameraScene.setActiveCamera(*invalidCamera));
    ASSERT_TRUE(invalidCameraScene.setParent(*invalidCamera, *cameraParent, panda::scene::ReparentMode::KeepLocal));
    auto invalidCameraBuilder = panda::scene::detail::SceneRenderViewBuilder {invalidCameraScene};
    EXPECT_FALSE(invalidCameraBuilder.build(1.0F));

    auto scene = panda::scene::detail::SceneState {};
    const auto camera = scene.createEntity({});
    ASSERT_TRUE(camera);
    ASSERT_TRUE(scene.setCamera(*camera, panda::rendering::PerspectiveLens {}));
    ASSERT_TRUE(scene.setActiveCamera(*camera));
    const auto parent = scene.createEntity({.name = {}, .localTransform = {.scale = glm::vec3 {maximumScale}}});
    ASSERT_TRUE(parent);
    const auto light = scene.createEntity({.name = {}, .localTransform = {.scale = glm::vec3 {maximumScale}}});
    ASSERT_TRUE(light);
    ASSERT_TRUE(scene.setLight(*light, panda::rendering::DirectionalLightSettings {}));
    ASSERT_TRUE(scene.setParent(*light, *parent, panda::scene::ReparentMode::KeepLocal));
    auto builder = panda::scene::detail::SceneRenderViewBuilder {scene};

    const auto view = builder.build(1.0F);

    ASSERT_FALSE(view);
    EXPECT_EQ(view.error().code, panda::ErrorCode::InvalidArgument);
}
