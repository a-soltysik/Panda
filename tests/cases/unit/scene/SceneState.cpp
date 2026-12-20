#include "SceneState.hpp"

#include <gtest/gtest.h>

#include <cmath>
#include <glm/ext/matrix_float4x4.hpp>
#include <glm/ext/quaternion_trigonometric.hpp>
#include <glm/ext/vector_float3.hpp>
#include <glm/geometric.hpp>
#include <glm/gtc/constants.hpp>
#include <limits>
#include <optional>
#include <panda/Error.hpp>
#include <panda/math/Transform.hpp>
#include <panda/rendering/Camera.hpp>
#include <panda/rendering/RenderView.hpp>
#include <panda/scene/Entity.hpp>
#include <panda/scene/Scene.hpp>
#include <type_traits>
#include <variant>

namespace
{
auto createObject(panda::scene::detail::SceneState& scene, const panda::scene::EntityDesc& description = {})
    -> panda::scene::Entity
{
    auto entity = scene.createEntity(description);
    EXPECT_TRUE(entity);
    return entity ? *entity : panda::scene::Entity {};
}

void expectMatrixNear(const glm::mat4& actual, const glm::mat4& expected)
{
    for (auto column = 0; column < 4; ++column)
    {
        for (auto row = 0; row < 4; ++row)
        {
            EXPECT_NEAR(actual[column][row], expected[column][row], 1.0e-5F);
        }
    }
}
}

TEST(SceneState, RejectsStaleAndCrossSceneHandlesAfterSlotReuse)
{
    auto firstScene = panda::scene::detail::SceneState {};
    auto secondScene = panda::scene::detail::SceneState {};
    const auto stale = createObject(firstScene);
    ASSERT_TRUE(firstScene.destroyEntity(stale));
    const auto replacement = createObject(firstScene);

    EXPECT_FALSE(firstScene.isAlive(stale));
    EXPECT_TRUE(firstScene.isAlive(replacement));
    EXPECT_FALSE(secondScene.isAlive(replacement));
    const auto staleResult = firstScene.getLocalTransform(stale);
    ASSERT_FALSE(staleResult);
    EXPECT_EQ(staleResult.error().code, panda::ErrorCode::InvalidArgument);
    EXPECT_FALSE(firstScene.setLocalTransform(stale, {}));
    EXPECT_FALSE(firstScene.getWorldMatrix(stale));
    EXPECT_FALSE(firstScene.getParent(stale));
    const auto staleId = firstScene.getObjectId(stale);
    ASSERT_FALSE(staleId);
    EXPECT_EQ(staleId.error().code, panda::ErrorCode::InvalidArgument);
    EXPECT_FALSE(firstScene.setParent(stale, std::nullopt, panda::scene::ReparentMode::KeepLocal));
    EXPECT_FALSE(firstScene.destroyEntity(stale));
    EXPECT_FALSE(firstScene.setMesh(stale, std::nullopt));
    EXPECT_FALSE(firstScene.setActiveCamera(stale));
    const auto foreignResult = secondScene.getLocalTransform(replacement);
    ASSERT_FALSE(foreignResult);
    EXPECT_EQ(foreignResult.error().code, panda::ErrorCode::InvalidArgument);
    const auto foreignId = secondScene.getObjectId(replacement);
    ASSERT_FALSE(foreignId);
    EXPECT_EQ(foreignId.error().code, panda::ErrorCode::InvalidArgument);
    EXPECT_TRUE(firstScene.getObjectId(replacement));
}

TEST(SceneState, GeneratesStableObjectIdsAndRejectsReuse)
{
    auto scene = panda::scene::detail::SceneState {};
    EXPECT_FALSE(scene.createEntity(
        {.name = {}, .localTransform = {.position = {std::numeric_limits<float>::quiet_NaN(), 0.0F, 0.0F}}}));
    const auto explicitId = panda::scene::ObjectId {0x0123456789abcdefULL};
    EXPECT_FALSE(scene.getObjectId(panda::scene::Entity {}));
    EXPECT_FALSE(scene.findEntity(panda::scene::ObjectId {0}));
    EXPECT_FALSE(scene.createEntity(
        explicitId,
        {.name = {}, .localTransform = {.position = {std::numeric_limits<float>::quiet_NaN(), 0.0F, 0.0F}}}));

    const auto object = scene.createEntity(explicitId, {.name = "explicit"});
    ASSERT_TRUE(object);
    const auto resolvedId = scene.getObjectId(*object);
    ASSERT_TRUE(resolvedId);
    EXPECT_EQ(*resolvedId, explicitId);
    const auto foundObject = scene.findEntity(explicitId);
    ASSERT_TRUE(foundObject.has_value()) << "The explicit ObjectId should resolve while its entity is alive";
    EXPECT_EQ(foundObject.value(), *object);
    EXPECT_FALSE(scene.createEntity(explicitId, {.name = "duplicate"}));
    ASSERT_TRUE(scene.destroyEntity(*object));
    EXPECT_FALSE(scene.findEntity(explicitId));
    EXPECT_FALSE(scene.createEntity(explicitId, {.name = "reused"}));

    const auto generated = createObject(scene);
    const auto generatedId = scene.getObjectId(generated);
    ASSERT_TRUE(generatedId);
    EXPECT_NE(*generatedId, explicitId);
    ASSERT_TRUE(scene.destroyEntity(generated));
    const auto replacement = createObject(scene);
    const auto replacementId = scene.getObjectId(replacement);
    ASSERT_TRUE(replacementId);
    EXPECT_NE(*replacementId, *generatedId);
    EXPECT_FALSE(scene.findEntity(*generatedId));
}

TEST(SceneState, AdvancesGeneratedObjectIdPastExplicitCollision)
{
    auto scene = panda::scene::detail::SceneState {};
    ASSERT_TRUE(scene.createEntity(panda::scene::ObjectId {1}, {.name = "explicit"}));

    const auto generated = createObject(scene);
    const auto generatedId = scene.getObjectId(generated);

    ASSERT_TRUE(generatedId);
    EXPECT_EQ(generatedId->getValue(), 2);
}

TEST(SceneSnapshot, PartialAggregateInitializationLeavesOptionalStateEmpty)
{
    static_assert(std::is_aggregate_v<panda::scene::SceneSnapshot>);
    static_assert(std::is_aggregate_v<panda::scene::SceneSnapshot::Object>);
    const auto snapshot = panda::scene::SceneSnapshot {.documentId = panda::scene::DocumentId {1}};
    EXPECT_FALSE(snapshot.activeCameraId.has_value());
    EXPECT_FALSE(snapshot.environment.has_value());
    EXPECT_FALSE(snapshot.skybox.has_value());
    EXPECT_TRUE(snapshot.materials.empty());
    EXPECT_TRUE(snapshot.objects.empty());
    EXPECT_FLOAT_EQ(snapshot.settings.ambientIntensity, 0.06F);

    const auto object = panda::scene::SceneSnapshot::Object {.id = panda::scene::ObjectId {1}};
    EXPECT_TRUE(object.name.empty());
    EXPECT_TRUE(object.visible);
    EXPECT_FALSE(object.parentId.has_value());
    EXPECT_FALSE(object.mesh.has_value());
    EXPECT_FALSE(object.camera.has_value());
    EXPECT_FALSE(object.light.has_value());
}

TEST(ObjectId, RetainsItsValueAndOrdersNumerically)
{
    const auto zero = panda::scene::ObjectId {0};
    const auto larger = panda::scene::ObjectId {0x0123456789abcdefULL};
    EXPECT_EQ(zero.getValue(), 0);
    EXPECT_EQ(larger.getValue(), 0x0123456789abcdefULL);
    EXPECT_LT(zero, larger);
}

TEST(SceneState, EditsNamesAndWorldTransformOnRootAndRejectsEmptyHandles)
{
    auto scene = panda::scene::detail::SceneState {};
    const auto empty = panda::scene::Entity {};
    EXPECT_FALSE(scene.isAlive(empty));
    EXPECT_FALSE(scene.getName(empty));
    EXPECT_FALSE(scene.setName(empty, "ignored"));
    EXPECT_FALSE(scene.setWorldTransform(empty, {}));

    const auto root = createObject(scene, {.name = "Root"});
    ASSERT_TRUE(scene.setName(root, "Renamed"));
    const auto name = scene.getName(root);
    ASSERT_TRUE(name);
    EXPECT_EQ(*name, "Renamed");
    const auto parent = scene.getParent(root);
    ASSERT_TRUE(parent);
    EXPECT_FALSE(*parent);

    const auto rotation = glm::angleAxis(glm::quarter_pi<float>(), glm::vec3 {0.0F, 1.0F, 0.0F});
    const panda::math::Transform requested {
        .position = {3.0F, -2.0F, 5.0F},
        .rotation = rotation
    };
    const auto expected = panda::math::createModelMatrix(requested);
    ASSERT_TRUE(expected);
    ASSERT_TRUE(scene.setWorldTransform(root, requested));
    const auto world = scene.getWorldMatrix(root);
    ASSERT_TRUE(world);
    expectMatrixNear(*world, *expected);

    const auto invalid =
        scene.setWorldTransform(root,
                                {
                                    .position = {std::numeric_limits<float>::quiet_NaN(), 0.0F, 0.0F}
    });
    EXPECT_FALSE(invalid);
    const auto unchanged = scene.getWorldMatrix(root);
    ASSERT_TRUE(unchanged);
    expectMatrixNear(*unchanged, *expected);
}

TEST(SceneState, RejectsForeignParentsInvalidModesAndOverflowingWorldTransforms)
{
    auto scene = panda::scene::detail::SceneState {};
    auto otherScene = panda::scene::detail::SceneState {};
    const auto child = createObject(scene);
    const auto foreignParent = createObject(otherScene);
    EXPECT_FALSE(scene.setParent(child, foreignParent, panda::scene::ReparentMode::KeepLocal));
    EXPECT_FALSE(scene.destroySubtree(panda::scene::Entity {}));

    const auto hugeScale = glm::vec3 {1.0e20F, 1.0e20F, 1.0e20F};
    const auto parent = createObject(scene, {.name = {}, .localTransform = {.scale = hugeScale}});
    const auto overflowingChild = createObject(scene, {.name = {}, .localTransform = {.scale = hugeScale}});
    ASSERT_TRUE(scene.setParent(overflowingChild, parent, panda::scene::ReparentMode::KeepLocal));
    EXPECT_FALSE(scene.getWorldMatrix(overflowingChild));
    EXPECT_FALSE(scene.setParent(overflowingChild, std::nullopt, panda::scene::ReparentMode::KeepWorld));

    const auto overflowingGrandchild = createObject(scene);
    ASSERT_TRUE(scene.setParent(overflowingGrandchild, overflowingChild, panda::scene::ReparentMode::KeepLocal));
    EXPECT_FALSE(scene.setLocalTransform(overflowingGrandchild, {}));

    const auto reparentCandidate = createObject(scene);
    EXPECT_FALSE(scene.setParent(reparentCandidate, overflowingChild, panda::scene::ReparentMode::KeepWorld));

    const auto firstParent = createObject(scene);
    const auto secondParent = createObject(scene);
    const auto movedChild = createObject(scene);
    ASSERT_TRUE(scene.setParent(movedChild, firstParent, panda::scene::ReparentMode::KeepLocal));
    ASSERT_TRUE(scene.setParent(movedChild, secondParent, panda::scene::ReparentMode::KeepLocal));
    const auto movedParent = scene.getParent(movedChild);
    ASSERT_TRUE(movedParent);
    ASSERT_TRUE(movedParent->has_value());
    EXPECT_EQ(movedParent->value(), secondParent);
    ASSERT_TRUE(scene.destroyEntity(movedChild));

    const auto tinyScale = glm::vec3 {1.0e-6F};
    auto singularParent = createObject(scene, {.name = {}, .localTransform = {.scale = tinyScale}});
    for (auto depth = 0; depth < 6; ++depth)
    {
        const auto childAtDepth = createObject(scene, {.name = {}, .localTransform = {.scale = tinyScale}});
        ASSERT_TRUE(scene.setParent(childAtDepth, singularParent, panda::scene::ReparentMode::KeepLocal));
        singularParent = childAtDepth;
    }
    const auto keepWorldChild = createObject(scene);
    EXPECT_FALSE(scene.setParent(keepWorldChild, singularParent, panda::scene::ReparentMode::KeepWorld));

    const auto editableChild = createObject(scene);
    ASSERT_TRUE(scene.setParent(editableChild, parent, panda::scene::ReparentMode::KeepLocal));
    const auto before = scene.getLocalTransform(editableChild);
    ASSERT_TRUE(before);
    EXPECT_FALSE(scene.setLocalTransform(editableChild, {.scale = hugeScale}));
    const auto after = scene.getLocalTransform(editableChild);
    ASSERT_TRUE(after);
    EXPECT_EQ(after->scale, before->scale);
}

TEST(SceneState, CachesWorldTransformsAndAllowsShearInWorldMatrices)
{
    auto scene = panda::scene::detail::SceneState {};
    const auto parent = createObject(scene, {.name = {}, .localTransform = {.position = {3.0F, 2.0F, 1.0F}}});
    const auto child = createObject(
        scene,
        {.name = {},
         .localTransform = {.rotation = glm::angleAxis(glm::quarter_pi<float>(), glm::vec3 {0.0F, 0.0F, 1.0F})}});
    ASSERT_TRUE(scene.setLocalTransform(parent,
                                        {
                                            .position = {5.0F, 0.0F, 0.0F},
                                            .scale = {2.0F, 1.0F, 1.0F}
    }));
    ASSERT_TRUE(scene.setParent(child, parent, panda::scene::ReparentMode::KeepLocal));
    const auto world = scene.getWorldMatrix(child);
    ASSERT_TRUE(world);
    const auto firstBasis = glm::vec3 {(*world)[0]};
    const auto secondBasis = glm::vec3 {(*world)[1]};
    EXPECT_GT(std::abs(glm::dot(glm::normalize(firstBasis), glm::normalize(secondBasis))), 1.0e-3F);

    ASSERT_TRUE(scene.setLocalTransform(parent,
                                        {
                                            .position = {7.0F, 0.0F, 0.0F}
    }));
    const auto updated = scene.getWorldMatrix(child);
    ASSERT_TRUE(updated);
    EXPECT_NEAR((*updated)[3].x, 7.0F, 1.0e-6F);
}

TEST(SceneState, RejectsKeepWorldReparentThatWouldRequireShearWithoutChangingParent)
{
    auto scene = panda::scene::detail::SceneState {};
    const auto child = createObject(
        scene,
        {.name = {},
         .localTransform = {.rotation = glm::angleAxis(glm::quarter_pi<float>(), glm::vec3 {0.0F, 0.0F, 1.0F})}});
    const auto parent = createObject(scene, {.name = {}, .localTransform = {.scale = {2.0F, 1.0F, 1.0F}}});
    const auto originalWorld = scene.getWorldMatrix(child);
    ASSERT_TRUE(originalWorld);

    const auto result = scene.setParent(child, parent, panda::scene::ReparentMode::KeepWorld);

    EXPECT_FALSE(result);
    EXPECT_FALSE(scene.getParent(child).value());
    const auto worldAfterFailure = scene.getWorldMatrix(child);
    ASSERT_TRUE(worldAfterFailure);
    EXPECT_EQ(*worldAfterFailure, *originalWorld);
}

TEST(SceneState, RejectsCyclesAndSingleObjectDeletionWithChildren)
{
    auto scene = panda::scene::detail::SceneState {};
    const auto parent = createObject(scene);
    const auto child = createObject(scene);
    ASSERT_TRUE(scene.setParent(child, parent, panda::scene::ReparentMode::KeepLocal));

    EXPECT_FALSE(scene.setParent(parent, child, panda::scene::ReparentMode::KeepLocal));
    EXPECT_FALSE(scene.destroyEntity(parent));
    ASSERT_TRUE(scene.destroySubtree(parent));
    EXPECT_FALSE(scene.isAlive(parent));
    EXPECT_FALSE(scene.isAlive(child));
}

TEST(SceneState, RejectsInvalidTransformWithoutReplacingPreviousValue)
{
    auto scene = panda::scene::detail::SceneState {};
    const auto entity = createObject(scene, {.name = {}, .localTransform = {.position = {1.0F, 2.0F, 3.0F}}});
    const auto before = scene.getLocalTransform(entity);
    ASSERT_TRUE(before);

    const auto invalid =
        scene.setLocalTransform(entity,
                                {
                                    .position = {std::numeric_limits<float>::quiet_NaN(), 0.0F, 0.0F}
    });

    EXPECT_FALSE(invalid);
    const auto after = scene.getLocalTransform(entity);
    ASSERT_TRUE(after);
    EXPECT_EQ(after->position, before->position);
}

TEST(SceneState, SetsWorldTransformRelativeToTranslatedRotatedParent)
{
    auto scene = panda::scene::detail::SceneState {};
    const auto parentRotation = glm::angleAxis(glm::half_pi<float>(), glm::vec3 {0.0F, 1.0F, 0.0F});
    const auto parent = createObject(scene,
                                     {
                                         .name = {},
                                         .localTransform = {.position = {3.0F, -2.0F, 1.0F},
                                                  .rotation = parentRotation,
                                                  .scale = glm::vec3 {2.0F}}
    });
    const auto child = createObject(scene);
    ASSERT_TRUE(scene.setParent(child, parent, panda::scene::ReparentMode::KeepLocal));
    const auto requestedRotation = glm::angleAxis(glm::quarter_pi<float>(), glm::vec3 {1.0F, 0.0F, 0.0F});
    const panda::math::Transform requested {
        .position = {8.0F, 4.0F, -3.0F},
        .rotation = requestedRotation,
        .scale = glm::vec3 {1.5F}
    };
    const auto expected = panda::math::createModelMatrix(requested);
    ASSERT_TRUE(expected);

    ASSERT_TRUE(scene.setWorldTransform(child, requested));

    const auto world = scene.getWorldMatrix(child);
    ASSERT_TRUE(world);
    expectMatrixNear(*world, *expected);
}

TEST(SceneState, RejectsWorldTransformThatWouldRequireLocalShearWithoutChangingTransform)
{
    auto scene = panda::scene::detail::SceneState {};
    const auto parent = createObject(scene, {.name = {}, .localTransform = {.scale = {2.0F, 1.0F, 1.0F}}});
    const auto child = createObject(scene, {.name = {}, .localTransform = {.position = {0.5F, 1.0F, -2.0F}}});
    ASSERT_TRUE(scene.setParent(child, parent, panda::scene::ReparentMode::KeepLocal));
    const auto localBefore = scene.getLocalTransform(child);
    const auto worldBefore = scene.getWorldMatrix(child);
    ASSERT_TRUE(localBefore);
    ASSERT_TRUE(worldBefore);
    const auto requestedRotation = glm::angleAxis(glm::quarter_pi<float>(), glm::vec3 {0.0F, 0.0F, 1.0F});
    const panda::math::Transform requested {
        .position = {4.0F, 1.0F, 2.0F},
        .rotation = requestedRotation
    };

    const auto result = scene.setWorldTransform(child, requested);

    ASSERT_FALSE(result);
    EXPECT_EQ(result.error().code, panda::ErrorCode::InvalidArgument);
    const auto localAfter = scene.getLocalTransform(child);
    const auto worldAfter = scene.getWorldMatrix(child);
    ASSERT_TRUE(localAfter);
    ASSERT_TRUE(worldAfter);
    EXPECT_EQ(localAfter->position, localBefore->position);
    EXPECT_EQ(localAfter->rotation, localBefore->rotation);
    EXPECT_EQ(localAfter->scale, localBefore->scale);
    expectMatrixNear(*worldAfter, *worldBefore);
}

namespace
{
auto selectCamera(panda::scene::detail::SceneState& scene) -> panda::scene::Entity
{
    const auto camera = createObject(scene);
    EXPECT_TRUE(scene.setCamera(camera, panda::rendering::PerspectiveLens {}));
    EXPECT_TRUE(scene.setActiveCamera(camera));
    return camera;
}
}

TEST(SceneState, RequiresActiveCameraAndClearsSelectionOnDeletion)
{
    auto scene = panda::scene::detail::SceneState {};
    EXPECT_FALSE(scene.createRenderView(1.0F));
    const auto camera = selectCamera(scene);
    ASSERT_TRUE(scene.createRenderView(1.0F));
    ASSERT_TRUE(scene.setActiveCamera(std::nullopt));
    EXPECT_FALSE(scene.getSnapshot().activeCameraId);
    EXPECT_FALSE(scene.createRenderView(1.0F));
    ASSERT_TRUE(scene.setActiveCamera(camera));
    ASSERT_TRUE(scene.destroyEntity(camera));
    const auto replacement = createObject(scene);
    ASSERT_TRUE(scene.setCamera(replacement, panda::rendering::PerspectiveLens {}));
    EXPECT_FALSE(scene.createRenderView(1.0F));
}

TEST(SceneState, SnapshotIncludesCameraLensAndActiveCameraIdentity)
{
    auto scene = panda::scene::detail::SceneState {};
    const auto camera = createObject(scene);
    const auto objectId = scene.getObjectId(camera);
    ASSERT_TRUE(objectId);

    const auto withoutCamera = scene.getSnapshot();
    ASSERT_EQ(withoutCamera.objects.size(), 1U);
    EXPECT_FALSE(withoutCamera.objects.front().camera);
    EXPECT_FALSE(withoutCamera.activeCameraId);

    ASSERT_TRUE(scene.setCamera(camera, panda::rendering::PerspectiveLens {}));
    ASSERT_TRUE(scene.setActiveCamera(camera));
    const auto perspective = scene.getSnapshot();
    ASSERT_TRUE(perspective.objects.front().camera);
    EXPECT_TRUE(std::holds_alternative<panda::rendering::PerspectiveLens>(*perspective.objects.front().camera));
    ASSERT_TRUE(perspective.activeCameraId);
    EXPECT_EQ(*perspective.activeCameraId, *objectId);

    ASSERT_TRUE(scene.setCamera(camera, panda::rendering::OrthographicLens {}));
    const auto orthographic = scene.getSnapshot();
    ASSERT_TRUE(orthographic.objects.front().camera);
    EXPECT_TRUE(std::holds_alternative<panda::rendering::OrthographicLens>(*orthographic.objects.front().camera));
}

TEST(SceneState, ReturnsSnapshotForOneLiveObject)
{
    auto scene = panda::scene::detail::SceneState {};
    const auto entity =
        createObject(scene, {.name = "Single object", .localTransform = {.position = {1.0F, 2.0F, 3.0F}}});
    const auto snapshot = scene.getObjectSnapshot(entity);
    ASSERT_TRUE(snapshot);
    EXPECT_EQ(snapshot->name, "Single object");
    EXPECT_EQ(snapshot->localTransform.position, (glm::vec3 {1.0F, 2.0F, 3.0F}));
    EXPECT_FALSE(snapshot->parentId);
    EXPECT_FALSE(snapshot->mesh);
    EXPECT_FALSE(snapshot->camera);
    EXPECT_FALSE(snapshot->light);

    ASSERT_TRUE(scene.destroyEntity(entity));
    EXPECT_FALSE(scene.getObjectSnapshot(entity));
}

TEST(SceneState, TransformsParentedLightAndKeepsReturnedSnapshotIndependent)
{
    auto scene = panda::scene::detail::SceneState {};
    selectCamera(scene);
    const auto parent = createObject(
        scene,
        {.name = {},
         .localTransform = {.rotation = glm::angleAxis(glm::half_pi<float>(), glm::vec3 {0.0F, 1.0F, 0.0F})}});
    const auto light = createObject(scene);
    ASSERT_TRUE(scene.setLight(light,
                               panda::rendering::DirectionalLightSettings {
                                   .color = {0.5F, 0.6F, 0.7F},
                                   .intensity = 2.0F,
                                   .shadow = {}
    }));
    ASSERT_TRUE(scene.setParent(light, parent, panda::scene::ReparentMode::KeepLocal));
    ASSERT_TRUE(scene.setVisible(parent, false));
    const auto first = scene.createRenderView(1.0F);
    ASSERT_TRUE(first);
    ASSERT_EQ(first->lights.size(), 1U);
    const auto& firstLight = std::get<panda::rendering::DirectionalLight>(first->lights.front());
    EXPECT_NEAR(firstLight.direction.x, -1.0F, 1.0e-5F);
    EXPECT_NEAR(firstLight.direction.z, 0.0F, 1.0e-5F);
    EXPECT_EQ(firstLight.settings.intensity, 2.0F);
    ASSERT_TRUE(scene.setVisible(light, false));
    const auto second = scene.createRenderView(1.0F);
    ASSERT_TRUE(second);
    EXPECT_TRUE(second->lights.empty());
    EXPECT_EQ(std::get<panda::rendering::DirectionalLight>(first->lights.front()).settings.intensity, 2.0F);
}

TEST(SceneState, CollectsVisibleLightsAndRejectsInvalidEdits)
{
    auto scene = panda::scene::detail::SceneState {};
    selectCamera(scene);
    const auto first = createObject(scene);
    const auto second = createObject(scene);
    ASSERT_TRUE(scene.setLight(first, panda::rendering::DirectionalLightSettings {.intensity = 2.0F, .shadow = {}}));
    EXPECT_FALSE(scene.setLight(first, panda::rendering::DirectionalLightSettings {.intensity = -1.0F, .shadow = {}}));
    EXPECT_FALSE(scene.setLight(first,
                                panda::rendering::DirectionalLightSettings {
                                    .color = {-1.0F, 0.0F, 0.0F},
                                    .shadow = {}
    }));
    EXPECT_FALSE(
        scene.setLight(first,
                       panda::rendering::DirectionalLightSettings {.intensity = std::numeric_limits<float>::quiet_NaN(),
                                                                   .shadow = {}}));
    EXPECT_FALSE(scene.setLight(
        first,
        panda::rendering::DirectionalLightSettings {.shadow = panda::rendering::ShadowSettings {.resolution = 768U}}));
    EXPECT_FALSE(
        scene.setLight(first,
                       panda::rendering::DirectionalLightSettings {.shadow = panda::rendering::ShadowSettings {},
                                                                   .shadowCoverageMeters = 0.0F}));
    auto view = scene.createRenderView(1.0F);
    ASSERT_TRUE(view);
    ASSERT_EQ(view->lights.size(), 1U);
    EXPECT_EQ(std::get<panda::rendering::DirectionalLight>(view->lights.front()).settings.intensity, 2.0F);
    ASSERT_TRUE(scene.setLight(second, panda::rendering::DirectionalLightSettings {}));
    view = scene.createRenderView(1.0F);
    ASSERT_TRUE(view);
    ASSERT_EQ(view->lights.size(), 2U);
    EXPECT_EQ(std::get<panda::rendering::DirectionalLight>(view->lights.back()).settings.intensity, 3.0F);
    ASSERT_TRUE(scene.setLight(second, std::nullopt));
    view = scene.createRenderView(1.0F);
    ASSERT_TRUE(view);
    ASSERT_EQ(view->lights.size(), 1U);
}

TEST(SceneState, ValidatesPointLightParameters)
{
    EXPECT_FLOAT_EQ(panda::rendering::PointLightSettings {}.rangeMeters, 10.0F);
    EXPECT_FLOAT_EQ(panda::rendering::PointLight {}.settings.rangeMeters, 10.0F);

    auto scene = panda::scene::detail::SceneState {};
    const auto point = createObject(scene);
    ASSERT_TRUE(scene.setLight(point, panda::rendering::PointLightSettings {.rangeMeters = 8.0F, .shadow = {}}));
    EXPECT_FALSE(scene.setLight(point, panda::rendering::PointLightSettings {.rangeMeters = 0.0F, .shadow = {}}));
    EXPECT_FALSE(scene.setLight(
        point,
        panda::rendering::PointLightSettings {.rangeMeters = std::numeric_limits<float>::infinity(), .shadow = {}}));
    EXPECT_FALSE(
        scene.setLight(point,
                       panda::rendering::PointLightSettings {.intensity = std::numeric_limits<float>::infinity(),
                                                             .rangeMeters = 8.0F,
                                                             .shadow = {}}));
    EXPECT_FALSE(scene.setLight(point,
                                panda::rendering::PointLightSettings {
                                    .color = {std::numeric_limits<float>::quiet_NaN(), 1.0F, 1.0F},
                                    .rangeMeters = 8.0F,
                                    .shadow = {}
    }));
    EXPECT_FALSE(scene.setLight(point,
                                panda::rendering::PointLightSettings {
                                    .color = {1.0F, -1.0F, 1.0F},
                                    .rangeMeters = 8.0F,
                                    .shadow = {}
    }));
    EXPECT_FALSE(
        scene.setLight(point,
                       panda::rendering::PointLightSettings {
                           .rangeMeters = 8.0F,
                           .shadow = panda::rendering::ShadowSettings {.resolution = {}, .normalOffset = -1.0F}
    }));
}

TEST(SceneState, ValidatesSpotLightParameters)
{
    EXPECT_FLOAT_EQ(panda::rendering::SpotLightSettings {}.rangeMeters, 10.0F);
    EXPECT_FLOAT_EQ(panda::rendering::SpotLight {}.settings.rangeMeters, 10.0F);

    auto scene = panda::scene::detail::SceneState {};
    const auto spot = createObject(scene);
    ASSERT_TRUE(scene.setLight(spot,
                               panda::rendering::SpotLightSettings {.rangeMeters = 8.0F,
                                                                    .innerConeAngleRadians = 0.2F,
                                                                    .outerConeAngleRadians = 0.4F,
                                                                    .shadow = {}}));
    EXPECT_FALSE(scene.setLight(spot, panda::rendering::SpotLightSettings {.rangeMeters = 0.0F, .shadow = {}}));
    EXPECT_FALSE(scene.setLight(
        spot,
        panda::rendering::SpotLightSettings {.rangeMeters = std::numeric_limits<float>::quiet_NaN(), .shadow = {}}));
    EXPECT_FALSE(scene.setLight(spot,
                                panda::rendering::SpotLightSettings {
                                    .color = {-1.0F, 1.0F, 1.0F},
                                    .rangeMeters = 8.0F,
                                    .innerConeAngleRadians = 0.2F,
                                    .outerConeAngleRadians = 0.4F,
                                    .shadow = {}
    }));
    EXPECT_FALSE(scene.setLight(spot,
                                panda::rendering::SpotLightSettings {.rangeMeters = 8.0F,
                                                                     .innerConeAngleRadians = -0.1F,
                                                                     .outerConeAngleRadians = 0.4F,
                                                                     .shadow = {}}));
    EXPECT_FALSE(scene.setLight(spot,
                                panda::rendering::SpotLightSettings {.rangeMeters = 8.0F,
                                                                     .innerConeAngleRadians = 0.4F,
                                                                     .outerConeAngleRadians = 0.4F,
                                                                     .shadow = {}}));
    EXPECT_FALSE(
        scene.setLight(spot,
                       panda::rendering::SpotLightSettings {.rangeMeters = 8.0F,
                                                            .innerConeAngleRadians = 0.2F,
                                                            .outerConeAngleRadians = glm::half_pi<float>() + 0.1F,
                                                            .shadow = {}}));
    EXPECT_FALSE(scene.setLight(
        spot,
        panda::rendering::SpotLightSettings {.rangeMeters = 8.0F,
                                             .innerConeAngleRadians = std::numeric_limits<float>::quiet_NaN(),
                                             .outerConeAngleRadians = 0.4F,
                                             .shadow = {}}));
    EXPECT_FALSE(scene.setLight(
        spot,
        panda::rendering::SpotLightSettings {.rangeMeters = 8.0F,
                                             .innerConeAngleRadians = 0.2F,
                                             .outerConeAngleRadians = std::numeric_limits<float>::infinity(),
                                             .shadow = {}}));
    EXPECT_FALSE(scene.setLight(
        spot,
        panda::rendering::SpotLightSettings {
            .rangeMeters = 8.0F,
            .shadow = panda::rendering::ShadowSettings {.resolution = {},
                                                        .depthBias = std::numeric_limits<float>::quiet_NaN()}
    }));
}

TEST(SceneState, ValidatesCameraLensAspectAndInheritedPose)
{
    auto scene = panda::scene::detail::SceneState {};
    const auto camera = selectCamera(scene);
    EXPECT_FALSE(scene.createRenderView(0.0F));
    EXPECT_FALSE(scene.setCamera(camera, panda::rendering::PerspectiveLens {.nearPlane = -1.0F}));
    EXPECT_FALSE(scene.setCamera(
        camera,
        panda::rendering::PerspectiveLens {.verticalFieldOfViewRadians = std::numeric_limits<float>::quiet_NaN()}));
    EXPECT_FALSE(scene.setCamera(camera, panda::rendering::PerspectiveLens {.nearPlane = 2.0F, .farPlane = 2.0F}));
    EXPECT_TRUE(scene.createRenderView(1.0F));
    const auto parent = createObject(scene, {.name = {}, .localTransform = {.scale = {2.0F, 1.0F, 1.0F}}});
    ASSERT_TRUE(scene.setParent(camera, parent, panda::scene::ReparentMode::KeepLocal));
    EXPECT_FALSE(scene.createRenderView(1.0F));
    ASSERT_TRUE(scene.setLocalTransform(parent,
                                        {
                                            .position = {3.0F, 2.0F, 1.0F},
                                            .scale = {2.0F, 2.0F, 2.0F}
    }));
    const auto view = scene.createRenderView(1.0F);
    ASSERT_TRUE(view);
    EXPECT_EQ(view->camera.position, (glm::vec3 {3.0F, 2.0F, 1.0F}));
    ASSERT_TRUE(scene.setCamera(camera, std::nullopt));
    EXPECT_FALSE(scene.createRenderView(1.0F));
}

TEST(SceneState, BuildsOrthographicCameraAndSwitchesLensWithoutLosingSelection)
{
    auto scene = panda::scene::detail::SceneState {};
    const auto camera = createObject(scene);
    const auto inactiveCamera = createObject(scene);
    ASSERT_TRUE(
        scene.setCamera(camera,
                        panda::rendering::OrthographicLens {.height = 4.0F, .nearPlane = 0.1F, .farPlane = 100.0F}));
    ASSERT_TRUE(scene.setActiveCamera(camera));

    const auto orthographic = scene.createRenderView(2.0F);
    ASSERT_TRUE(orthographic);
    EXPECT_NEAR(orthographic->camera.viewProjection[0][0], 0.25F, 1.0e-6F);
    EXPECT_NEAR(orthographic->camera.viewProjection[1][1], -0.5F, 1.0e-6F);
    const auto nearClip = orthographic->camera.viewProjection * glm::vec4 {0.0F, 0.0F, -0.1F, 1.0F};
    const auto farClip = orthographic->camera.viewProjection * glm::vec4 {0.0F, 0.0F, -100.0F, 1.0F};
    EXPECT_NEAR(nearClip.z / nearClip.w, 0.0F, 1.0e-6F);
    EXPECT_NEAR(farClip.z / farClip.w, 1.0F, 1.0e-6F);

    ASSERT_TRUE(scene.setCamera(inactiveCamera, std::nullopt));
    ASSERT_TRUE(scene.setCamera(inactiveCamera, std::nullopt));
    EXPECT_TRUE(scene.createRenderView(2.0F));

    EXPECT_FALSE(
        scene.setCamera(camera,
                        panda::rendering::OrthographicLens {.height = std::numeric_limits<float>::quiet_NaN()}));
    ASSERT_TRUE(scene.setCamera(camera, panda::rendering::PerspectiveLens {}));
    ASSERT_TRUE(scene.setCamera(camera, panda::rendering::OrthographicLens {.height = 4.0F}));
    EXPECT_TRUE(scene.createRenderView(2.0F));
    EXPECT_TRUE(scene.getSnapshot().activeCameraId);
    ASSERT_TRUE(scene.setCamera(camera, std::nullopt));
    EXPECT_FALSE(scene.getSnapshot().activeCameraId);
    EXPECT_FALSE(scene.createRenderView(2.0F));
}

TEST(SceneState, RejectsUnrepresentableCameraProjectionAndViewMatrices)
{
    auto scene = panda::scene::detail::SceneState {};
    const auto camera = selectCamera(scene);
    const auto tinyAspect = std::numeric_limits<float>::denorm_min();
    EXPECT_FALSE(scene.createRenderView(tinyAspect));

    ASSERT_TRUE(scene.setCamera(camera, panda::rendering::OrthographicLens {}));
    EXPECT_FALSE(scene.createRenderView(tinyAspect));

    ASSERT_TRUE(scene.setCamera(camera, panda::rendering::PerspectiveLens {}));
    const auto largestPosition = std::numeric_limits<float>::max();
    ASSERT_TRUE(scene.setLocalTransform(camera,
                                        {
                                            .position = {largestPosition, 0.0F, 0.0F}
    }));
    const auto view = scene.createRenderView(1.0F);
    ASSERT_FALSE(view);
    EXPECT_EQ(view.error().code, panda::ErrorCode::InvalidArgument);
}

TEST(SceneState, RejectsDirectionalLightWithNonUniformWorldPose)
{
    auto scene = panda::scene::detail::SceneState {};
    selectCamera(scene);
    const auto parent = createObject(scene, {.name = {}, .localTransform = {.scale = {2.0F, 1.0F, 1.0F}}});
    const auto light = createObject(scene);
    ASSERT_TRUE(scene.setLight(light, panda::rendering::DirectionalLightSettings {}));
    ASSERT_TRUE(scene.setParent(light, parent, panda::scene::ReparentMode::KeepLocal));

    const auto view = scene.createRenderView(1.0F);

    ASSERT_FALSE(view);
    EXPECT_EQ(view.error().code, panda::ErrorCode::InvalidArgument);
}

TEST(SceneState, RejectsForeignComponentHandlesAndEmptyMeshes)
{
    auto scene = panda::scene::detail::SceneState {};
    auto other = panda::scene::detail::SceneState {};
    const auto foreign = createObject(other);
    const auto local = createObject(scene);
    EXPECT_FALSE(scene.setCamera(foreign, panda::rendering::PerspectiveLens {}));
    EXPECT_FALSE(scene.setCamera(foreign, panda::rendering::OrthographicLens {}));
    EXPECT_FALSE(scene.setLight(foreign, panda::rendering::DirectionalLightSettings {}));
    EXPECT_FALSE(scene.setVisible(foreign, false));
    EXPECT_FALSE(scene.setMesh(local, panda::scene::MeshComponent {}));
    EXPECT_FALSE(scene.setActiveCamera(local));
}

TEST(Entity, ComparesSceneSlotReuseAndExpiredIdentity)
{
    auto scene = panda::scene::detail::SceneState {};
    auto otherScene = panda::scene::detail::SceneState {};
    const auto first = createObject(scene);
    const auto otherSlot = createObject(scene);
    const auto foreign = createObject(otherScene);

    EXPECT_EQ(first, first);
    EXPECT_NE(first, otherSlot);
    EXPECT_NE(first, foreign);
    EXPECT_NE(foreign, first);

    ASSERT_TRUE(scene.destroyEntity(first));
    const auto replacement = createObject(scene);
    EXPECT_NE(first, replacement);

    const auto expired = [] {
        auto temporary = panda::scene::detail::SceneState {};
        return createObject(temporary);
    }();
    EXPECT_NE(expired, panda::scene::Entity {});
    EXPECT_NE(panda::scene::Entity {}, expired);
}

TEST(SceneState, IgnoresSmallPositiveUniformWorldScaleForCameraLens)
{
    auto scene = panda::scene::detail::SceneState {};
    const auto camera = selectCamera(scene);
    const auto original = scene.createRenderView(1.0F);
    ASSERT_TRUE(original);
    const auto parent = createObject(scene, {.name = {}, .localTransform = {.scale = {1.0e-6F, 1.0e-6F, 1.0e-6F}}});
    ASSERT_TRUE(scene.setLocalTransform(camera,
                                        {
                                            .scale = {1.0e-6F, 1.0e-6F, 1.0e-6F}
    }));
    ASSERT_TRUE(scene.setParent(camera, parent, panda::scene::ReparentMode::KeepLocal));
    const auto scaled = scene.createRenderView(1.0F);
    ASSERT_TRUE(scaled);
    EXPECT_EQ(scaled->camera.viewProjection, original->camera.viewProjection);
}

TEST(SceneState, KeepsWorldTransformUnderReflectedUniformParent)
{
    auto scene = panda::scene::detail::SceneState {};
    const auto child = createObject(
        scene,
        {
            .name = {},
            .localTransform = {.position = {1.0F, 2.0F, 3.0F},
                     .rotation = glm::angleAxis(glm::quarter_pi<float>(), glm::vec3 {0.0F, 1.0F, 0.0F})}
    });
    const auto parent =
        createObject(scene,
                     {
                         .name = {},
                         .localTransform = {.position = {4.0F, 0.0F, 0.0F}, .scale = {-2.0F, 2.0F, 2.0F}}
    });
    const auto original = scene.getWorldMatrix(child);
    ASSERT_TRUE(original);
    ASSERT_TRUE(scene.setParent(child, parent, panda::scene::ReparentMode::KeepWorld));
    const auto local = scene.getLocalTransform(child);
    ASSERT_TRUE(local);
    EXPECT_LT(local->scale.x, 0.0F);
    const auto updated = scene.getWorldMatrix(child);
    ASSERT_TRUE(updated);
    expectMatrixNear(*updated, *original);
}

TEST(SceneState, ValidatesSettingsAndManagesRegisteredMaterials)
{
    auto scene = panda::scene::detail::SceneState {};
    const auto settings = panda::scene::SceneSettings {
        .ambientColor = {0.2F, 0.3F, 0.4F},
        .ambientIntensity = 0.5F,
        .environmentIntensity = 1.75F,
        .screenSpaceOcclusionEnabled = false,
        .requestedSampleCount = panda::rendering::SampleCount::Two,
        .backgroundColor = {0.6F, 0.7F, 0.8F}
    };
    ASSERT_TRUE(scene.setSettings(settings));
    EXPECT_EQ(scene.getSettings().ambientColor, settings.ambientColor);
    EXPECT_EQ(scene.getSettings().ambientIntensity, settings.ambientIntensity);
    EXPECT_EQ(scene.getSettings().environmentIntensity, settings.environmentIntensity);
    EXPECT_EQ(scene.getSettings().screenSpaceOcclusionEnabled, settings.screenSpaceOcclusionEnabled);
    EXPECT_EQ(scene.getSettings().requestedSampleCount, settings.requestedSampleCount);
    EXPECT_EQ(scene.getSettings().backgroundColor, settings.backgroundColor);

    auto invalidSettings = settings;
    invalidSettings.ambientColor.x = -1.0F;
    EXPECT_FALSE(scene.setSettings(invalidSettings));
    invalidSettings = settings;
    invalidSettings.ambientIntensity = std::numeric_limits<float>::quiet_NaN();
    EXPECT_FALSE(scene.setSettings(invalidSettings));
    invalidSettings = settings;
    invalidSettings.environmentIntensity = -1.0F;
    EXPECT_FALSE(scene.setSettings(invalidSettings));
    invalidSettings = settings;
    invalidSettings.environmentIntensity = std::numeric_limits<float>::infinity();
    EXPECT_FALSE(scene.setSettings(invalidSettings));
    invalidSettings = settings;
    invalidSettings.backgroundColor.x = std::numeric_limits<float>::infinity();
    EXPECT_FALSE(scene.setSettings(invalidSettings));
    invalidSettings = settings;
    // NOLINTNEXTLINE(clang-analyzer-optin.core.EnumCastOutOfRange) -- Test invalid scene settings.
    invalidSettings.requestedSampleCount = static_cast<panda::rendering::SampleCount>(3);
    EXPECT_FALSE(scene.setSettings(invalidSettings));
    EXPECT_EQ(scene.getSettings().ambientColor, settings.ambientColor);
    invalidSettings = settings;
    invalidSettings.requestedSampleCount = panda::rendering::SampleCount::One;
    EXPECT_TRUE(scene.setSettings(invalidSettings));
    EXPECT_TRUE(scene.setSettings(settings));

    auto material = panda::rendering::Material {};
    material.baseColor = {0.1F, 0.2F, 0.3F, 0.4F};
    const auto materialId = scene.createMaterial(material);
    ASSERT_TRUE(materialId);
    EXPECT_EQ(materialId->getValue(), 1U);
    EXPECT_FALSE(scene.getMaterial(panda::scene::MaterialId {99}));
    const auto registered = scene.getMaterial(*materialId);
    ASSERT_TRUE(registered);
    EXPECT_EQ(registered->baseColor, material.baseColor);

    material.roughness = 0.25F;
    ASSERT_TRUE(scene.setMaterial(*materialId, material));
    EXPECT_FLOAT_EQ(scene.getMaterial(*materialId)->roughness, 0.25F);
    EXPECT_FALSE(scene.setMaterial(panda::scene::MaterialId {99}, material));

    const auto object = createObject(scene);
    EXPECT_FALSE(scene.setEntityMaterial(panda::scene::Entity {}, *materialId));
    EXPECT_FALSE(scene.setEntityMaterial(object, *materialId));
}
