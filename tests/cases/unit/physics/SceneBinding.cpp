#include <gtest/gtest.h>

#include <chrono>
#include <expected>
#include <initializer_list>
#include <panda/Error.hpp>
#include <panda/math/Transform.hpp>
#include <panda/physics/World.hpp>
#include <panda/physics/scene/SceneBinding.hpp>
#include <panda/scene/Entity.hpp>
#include <panda/scene/Scene.hpp>
#include <utility>

namespace
{
auto createEntity(panda::scene::Scene& scene, panda::math::Transform transform = {}) -> panda::scene::Entity
{
    auto entity = scene.createEntity({.name = "Physics object", .localTransform = transform});
    EXPECT_TRUE(entity);
    return entity ? *entity : panda::scene::Entity {};
}

auto stepAndPublish(panda::physics::scene::SceneBinding& binding) -> bool
{
    const auto result = binding.step();
    return static_cast<bool>(result);
}
}

TEST(SceneBindingDeathTest, RejectsInvalidOwnersAtCreation)
{
    auto scene = panda::scene::Scene {};
    auto world = panda::physics::World {};
    auto liveScene = std::move(scene);
    auto liveWorld = std::move(world);
    EXPECT_DEATH(std::ignore = panda::physics::scene::SceneBinding::create(liveWorld, scene),
                 "Cannot bind a moved-from Scene");
    EXPECT_DEATH(std::ignore = panda::physics::scene::SceneBinding::create(world, liveScene),
                 "Cannot bind a moved-from World");
}

TEST(SceneBinding, MoveAssignmentTransfersBoundAssociations)
{
    auto scene = panda::scene::Scene {};
    auto world = panda::physics::World {};
    const auto entity = createEntity(scene);
    const auto body = world.createBody({});
    ASSERT_TRUE(body);
    auto source = panda::physics::scene::SceneBinding::create(world, scene);
    auto destination = panda::physics::scene::SceneBinding::create(world, scene);
    ASSERT_TRUE(source);
    ASSERT_TRUE(destination);
    ASSERT_TRUE(source->bind(*body, entity));

    *destination = std::move(*source);

    EXPECT_FALSE(source->isValid());
    ASSERT_TRUE(destination->isValid());
    ASSERT_TRUE(stepAndPublish(*destination));
    EXPECT_TRUE(scene.getLocalTransform(entity));
}

TEST(SceneBinding, SynchronizesEachDueTick)
{
    auto world = panda::physics::World {};
    auto scene = panda::scene::Scene {};
    ASSERT_TRUE(world.setFixedTimeStep(std::chrono::milliseconds {125}));
    const auto entity = createEntity(scene);
    const auto body = world.createBody({
        .linearVelocity = {1.0F, 0.0F, 0.0F}
    });
    ASSERT_TRUE(body);
    auto binding = panda::physics::scene::SceneBinding::create(world, scene);
    ASSERT_TRUE(binding);
    ASSERT_TRUE(binding->bind(*body, entity));
    ASSERT_TRUE(world.update(std::chrono::milliseconds {250}, [&]() -> panda::Result<void> {
        const auto result = binding->step();
        if (!result)
        {
            return result;
        }
        EXPECT_FLOAT_EQ(scene.getLocalTransform(entity)->position.x, world.getBodyState(*body)->pose.position.x);
        return {};
    }));
    EXPECT_FLOAT_EQ(scene.getLocalTransform(entity)->position.x, 0.25F);
}

TEST(SceneBinding, StopsSynchronizingAfterBindingDestruction)
{
    auto world = panda::physics::World {};
    auto scene = panda::scene::Scene {};
    ASSERT_TRUE(world.setFixedTimeStep(std::chrono::milliseconds {125}));
    const auto entity = createEntity(scene);
    const auto body = world.createBody({
        .linearVelocity = {1.0F, 0.0F, 0.0F}
    });
    ASSERT_TRUE(body);
    {
        auto binding = panda::physics::scene::SceneBinding::create(world, scene);
        ASSERT_TRUE(binding);
        ASSERT_TRUE(binding->bind(*body, entity));
        ASSERT_TRUE(binding->step());
    }
    ASSERT_TRUE(world.update(std::chrono::milliseconds {125}));
    EXPECT_FLOAT_EQ(scene.getLocalTransform(entity)->position.x, 0.125F);
    EXPECT_FLOAT_EQ(world.getBodyState(*body)->pose.position.x, 0.25F);
}

TEST(SceneBinding, PublishesDynamicMotionAndAcceptsExplicitTeleport)
{
    auto scene = panda::scene::Scene {};
    auto world = panda::physics::World {};
    ASSERT_TRUE(world.setGravity({0.0F, 0.0F, 0.0F}));
    ASSERT_TRUE(world.setFixedTimeStep(std::chrono::milliseconds {100}));
    const auto entity = createEntity(scene,
                                     {
                                         .position = {2.0F, 0.0F, 0.0F}
    });
    const auto body = world.createBody({});
    ASSERT_TRUE(body);
    auto binding = panda::physics::scene::SceneBinding::create(world, scene);
    ASSERT_TRUE(binding);
    ASSERT_TRUE(binding->bind(*body, entity));
    ASSERT_TRUE(world.setLinearVelocity(*body, {1.0F, 0.0F, 0.0F}));
    ASSERT_TRUE(stepAndPublish(*binding));
    auto transform = scene.getLocalTransform(entity);
    ASSERT_TRUE(transform);
    EXPECT_NEAR(transform->position.x, 2.1F, 1.0e-5F);

    ASSERT_TRUE(world.teleport(*body,
                               {
                                   .position = {8.0F, 0.0F, 0.0F}
    }));
    ASSERT_TRUE(stepAndPublish(*binding));
    transform = scene.getLocalTransform(entity);
    ASSERT_TRUE(transform);
    EXPECT_NEAR(transform->position.x, 8.0F, 1.0e-5F);

    transform->position.x = 9.0F;
    ASSERT_TRUE(scene.setLocalTransform(entity, *transform));
    EXPECT_FALSE(binding->step());
    ASSERT_TRUE(world.teleport(*body,
                               {
                                   .position = {9.0F, 0.0F, 0.0F}
    }));
    ASSERT_TRUE(stepAndPublish(*binding));
}

TEST(SceneBinding, UsesKinematicEntityChangesAsTargets)
{
    auto scene = panda::scene::Scene {};
    auto world = panda::physics::World {};
    ASSERT_TRUE(world.setGravity({0.0F, 0.0F, 0.0F}));
    ASSERT_TRUE(world.setFixedTimeStep(std::chrono::milliseconds {100}));
    const auto entity = createEntity(scene);
    const auto body = world.createBody({.type = panda::physics::BodyType::Kinematic});
    ASSERT_TRUE(body);
    auto binding = panda::physics::scene::SceneBinding::create(world, scene);
    ASSERT_TRUE(binding);
    ASSERT_TRUE(binding->bind(*body, entity));
    auto transform = scene.getLocalTransform(entity);
    ASSERT_TRUE(transform);
    transform->position.x = 1.0F;
    ASSERT_TRUE(scene.setLocalTransform(entity, *transform));
    ASSERT_TRUE(stepAndPublish(*binding));
    EXPECT_NEAR(world.getBodyState(*body)->linearVelocity.x, 10.0F, 1.0e-5F);
    EXPECT_NEAR(scene.getLocalTransform(entity)->position.x, 1.0F, 1.0e-5F);
}

TEST(SceneBinding, RejectsUnsupportedTransformsAndRequiresExplicitStaticReconfiguration)
{
    auto scene = panda::scene::Scene {};
    auto world = panda::physics::World {};
    const auto scaled = createEntity(scene,
                                     {
                                         .scale = {2.0F, 1.0F, 1.0F}
    });
    const auto scaledBody = world.createBody({});
    ASSERT_TRUE(scaledBody);
    auto binding = panda::physics::scene::SceneBinding::create(world, scene);
    ASSERT_TRUE(binding);
    EXPECT_FALSE(binding->bind(*scaledBody, scaled));

    const auto parent = createEntity(scene);
    const auto child = createEntity(scene);
    ASSERT_TRUE(scene.setParent(child, parent));
    const auto childBody = world.createBody({});
    ASSERT_TRUE(childBody);
    EXPECT_FALSE(binding->bind(*childBody, child));

    const auto fixedEntity = createEntity(scene);
    const auto fixedBody = world.createBody({.type = panda::physics::BodyType::Static});
    ASSERT_TRUE(fixedBody);
    ASSERT_TRUE(binding->bind(*fixedBody, fixedEntity));
    auto transform = scene.getLocalTransform(fixedEntity);
    ASSERT_TRUE(transform);
    transform->position.x = 3.0F;
    ASSERT_TRUE(scene.setLocalTransform(fixedEntity, *transform));
    EXPECT_FALSE(binding->step());
    transform->scale.x = 2.0F;
    ASSERT_TRUE(scene.setLocalTransform(fixedEntity, *transform));
    EXPECT_FALSE(binding->step());
    transform->scale.x = 1.0F;
    ASSERT_TRUE(scene.setLocalTransform(fixedEntity, *transform));
    ASSERT_TRUE(binding->reconfigureStaticPose(*fixedBody));
    ASSERT_TRUE(stepAndPublish(*binding));

    const auto duplicateBody = world.createBody({.type = panda::physics::BodyType::Static});
    ASSERT_TRUE(duplicateBody);
    EXPECT_FALSE(binding->bind(*duplicateBody, fixedEntity));
}

TEST(SceneBinding, DetachesDeletedEntitiesAndRejectsDuplicateBindings)
{
    auto scene = panda::scene::Scene {};
    auto world = panda::physics::World {};
    const auto entity = createEntity(scene);
    const auto body = world.createBody({});
    ASSERT_TRUE(body);
    auto binding = panda::physics::scene::SceneBinding::create(world, scene);
    ASSERT_TRUE(binding);
    ASSERT_TRUE(binding->bind(*body, entity));
    EXPECT_FALSE(binding->bind(*body, entity));
    ASSERT_TRUE(scene.destroyEntity(entity));
    ASSERT_TRUE(stepAndPublish(*binding));
    EXPECT_TRUE(world.getBodyState(*body));
    EXPECT_FALSE(binding->unbind(*body));
}

TEST(SceneBinding, PropagatesStaleAndForeignEntityErrors)
{
    auto scene = panda::scene::Scene {};
    auto other = panda::scene::Scene {};
    auto world = panda::physics::World {};
    const auto body = world.createBody({});
    ASSERT_TRUE(body);
    auto binding = panda::physics::scene::SceneBinding::create(world, scene);
    ASSERT_TRUE(binding);
    const auto stale = createEntity(scene);
    ASSERT_TRUE(scene.destroyEntity(stale));
    const auto foreign = createEntity(other);
    for (const auto& entity : {stale, foreign})
    {
        const auto expected = scene.getParent(entity);
        const auto actual = binding->bind(*body, entity);
        ASSERT_FALSE(expected);
        ASSERT_FALSE(actual);
        EXPECT_EQ(actual.error().code, expected.error().code);
        EXPECT_EQ(actual.error().message, expected.error().message);
        EXPECT_EQ(actual.error().source.line(), expected.error().source.line());
    }
}
