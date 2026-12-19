#include <gtest/gtest.h>

#include <chrono>
#include <cmath>
#include <expected>
#include <glm/ext/quaternion_trigonometric.hpp>
#include <glm/geometric.hpp>
#include <glm/gtc/constants.hpp>
#include <glm/trigonometric.hpp>
#include <limits>
#include <panda/base/Error.hpp>
#include <panda/physics/PhysicsWorld.hpp>
#include <stdexcept>
#include <thread>
#include <vector>

namespace
{
using panda::physics::Body;
using panda::physics::BodyDesc;
using panda::physics::BodyType;
using panda::physics::BoxShape;
using panda::physics::PhysicsWorld;
using panda::physics::PlaneShape;
using panda::physics::SphereShape;

auto createBody(PhysicsWorld& world, const BodyDesc& description) -> Body
{
    auto body = world.createBody(description);
    EXPECT_TRUE(body);
    return body ? *body : Body {};
}

auto getState(const PhysicsWorld& world, const Body& body) -> panda::physics::BodyState
{
    auto state = world.getBodyState(body);
    EXPECT_TRUE(state);
    return state ? *state : panda::physics::BodyState {};
}

auto pendulumHeadPose(float angle) -> panda::physics::Pose
{
    const auto down = glm::vec3 {glm::sin(angle), -glm::cos(angle), 0.0F};
    return {
        .position = glm::vec3 {0.0F, 4.4F, 0.0F}
           + 3.55F * down,
        .rotation = glm::angleAxis(angle, glm::vec3 {0.0F, 0.0F, 1.0F}
           )
    };
}
}

TEST(PhysicsWorld, PreservesSecondsAcrossCatchUpLimitsAndIntervalChanges)
{
    auto world = PhysicsWorld {};
    ASSERT_TRUE(world.setMaximumStepsPerUpdate(2));
    ASSERT_TRUE(world.setFixedTimeStep(std::chrono::milliseconds {125}));
    auto times = std::vector<double> {};
    ASSERT_TRUE(world.update(std::chrono::duration<double> {0.5625}, [&]() -> panda::Result<void> {
        times.push_back(static_cast<double>(world.getFixedTimeStep()->count()));
        return world.step();
    }));
    EXPECT_EQ(times, (std::vector {0.125, 0.125}));
    ASSERT_TRUE(world.setFixedTimeStep(std::chrono::milliseconds {250}));
    ASSERT_TRUE(world.update(std::chrono::milliseconds {0}, [&]() -> panda::Result<void> {
        times.push_back(static_cast<double>(world.getFixedTimeStep()->count()));
        return world.step();
    }));
    EXPECT_EQ(times, (std::vector {0.125, 0.125, 0.25}));
    ASSERT_TRUE(world.resetPendingTime());
    ASSERT_TRUE(world.update(std::chrono::duration<double> {0.1875}));
}

TEST(PhysicsWorld, RetriesOnlyUncommittedTimeAfterCallbackFailure)
{
    auto world = PhysicsWorld {};
    ASSERT_TRUE(world.setFixedTimeStep(std::chrono::milliseconds {125}));
    ASSERT_TRUE(world.setMaximumStepsPerUpdate(1));
    EXPECT_FALSE(world.setMaximumStepsPerUpdate(0));
    EXPECT_FALSE(world.update(std::chrono::seconds {-1}));
    EXPECT_FALSE(world.update(std::chrono::duration<double> {std::numeric_limits<double>::quiet_NaN()}));
    EXPECT_FALSE(world.update(std::chrono::duration<double> {std::numeric_limits<double>::infinity()}));
    auto failFirstTick = true;
    const auto failed = world.update(std::chrono::milliseconds {250}, [&]() -> panda::Result<void> {
        EXPECT_FALSE(world.update(std::chrono::milliseconds {0}));
        EXPECT_FALSE(world.setFixedTimeStep(std::chrono::milliseconds {500}));
        if (failFirstTick)
        {
            failFirstTick = false;
            throw std::runtime_error {"Step failed"};
        }
        return world.step();
    });
    ASSERT_FALSE(failed);
    EXPECT_EQ(failed.error().code, panda::ErrorCode::BackendFailure);
    EXPECT_FALSE(world.update(std::chrono::milliseconds {0}, []() -> panda::Result<void> {
        return {};
    }));
    EXPECT_FALSE(world.update(std::chrono::milliseconds {0}, []() -> panda::Result<void> {
        return std::unexpected(panda::makeError(panda::ErrorCode::InvalidArgument, "Input rejected"));
    }));
    auto times = std::vector<double> {};
    ASSERT_TRUE(world.update(std::chrono::milliseconds {0}, [&]() -> panda::Result<void> {
        times.push_back(static_cast<double>(world.getFixedTimeStep()->count()));
        return world.step();
    }));
    ASSERT_TRUE(world.update(std::chrono::milliseconds {0}));
    EXPECT_EQ(times, (std::vector {0.125}));
}

TEST(PhysicsWorld, ConsumesCommittedTimeWhenPublicationFails)
{
    auto world = PhysicsWorld {};
    ASSERT_TRUE(world.setFixedTimeStep(std::chrono::milliseconds {125}));
    const auto result = world.update(std::chrono::milliseconds {125}, [&]() -> panda::Result<void> {
        auto step = world.step();
        if (!step)
        {
            return step;
        }
        return std::unexpected(panda::makeError(panda::ErrorCode::BackendFailure, "Expected post-commit failure"));
    });
    ASSERT_FALSE(result);
    EXPECT_EQ(result.error().code, panda::ErrorCode::BackendFailure);
    EXPECT_TRUE(world.update(std::chrono::milliseconds {0}, []() -> panda::Result<void> {
        ADD_FAILURE();
        return {};
    }));
}

TEST(PhysicsWorld, IntegratesGravityForceAndImpulseWithOneFixedStep)
{
    auto world = PhysicsWorld {};
    ASSERT_TRUE(world.setGravity({0.0F, 0.0F, 0.0F}));
    ASSERT_TRUE(world.setFixedTimeStep(std::chrono::milliseconds {100}));
    const auto body = createBody(world, {.mass = 2.0F});

    ASSERT_TRUE(world.applyForce(body, {0.0F, 20.0F, 0.0F}));
    ASSERT_TRUE(world.applyImpulse(body, {2.0F, 0.0F, 0.0F}));
    ASSERT_TRUE(world.step());
    auto state = getState(world, body);
    EXPECT_NEAR(state.linearVelocity.x, 1.0F, 1.0e-5F);
    EXPECT_NEAR(state.linearVelocity.y, 1.0F, 1.0e-5F);
    EXPECT_NEAR(state.pose.position.x, 0.1F, 1.0e-5F);
    EXPECT_NEAR(state.pose.position.y, 0.1F, 1.0e-5F);

    ASSERT_TRUE(world.step());
    state = getState(world, body);
    EXPECT_NEAR(state.linearVelocity.y, 1.0F, 1.0e-5F);
    EXPECT_NEAR(state.pose.position.y, 0.2F, 1.0e-5F);
}

TEST(PhysicsWorld, RejectsInvalidDescriptionsAndCapsBodyCount)
{
    auto world = PhysicsWorld {};
    EXPECT_FALSE(world.createBody({.shape = BoxShape {}}));
    EXPECT_FALSE(world.createBody({.shape = SphereShape {0.0F}}));
    EXPECT_FALSE(world.createBody({.shape = PlaneShape {.normal = {0.0F, 2.0F, 0.0F}}}));
    EXPECT_FALSE(world.createBody({.mass = 0.0F}));
    EXPECT_FALSE(world.createBody({.pose = {.position = {std::numeric_limits<float>::infinity(), 0.0F, 0.0F}}}));
    EXPECT_FALSE(world.setFixedTimeStep(std::chrono::milliseconds {0}));
    EXPECT_FALSE(world.setFixedTimeStep(std::chrono::duration<float> {std::numeric_limits<float>::quiet_NaN()}));
    EXPECT_FALSE(world.setGravity({0.0F, std::numeric_limits<float>::infinity(), 0.0F}));
    ASSERT_TRUE(world.setMaximumBodyCount(1));
    const auto body = createBody(world, {});
    const auto full = world.createBody({});
    ASSERT_FALSE(full);
    EXPECT_EQ(full.error().code, panda::ErrorCode::ResourceExhausted);
    EXPECT_FALSE(world.setMaximumBodyCount(0));
    ASSERT_TRUE(world.setShape(body, SphereShape {2.0F}));
    EXPECT_FALSE(world.setStaticPose(body, {}));
    EXPECT_NEAR(std::get<SphereShape>(getState(world, body).shape).radius, 2.0F, 1.0e-5F);
}

TEST(PhysicsWorld, ReconfiguresStaticPlaneFromWorldPose)
{
    auto world = PhysicsWorld {};
    const auto plane = createBody(world, {.type = BodyType::Static, .shape = PlaneShape {}});
    const auto pose = panda::physics::Pose {
        .position = {2.0F, 0.0F, 0.0F},
        .rotation = glm::angleAxis(glm::half_pi<float>(), glm::vec3 {0.0F, 0.0F, 1.0F}
          )
    };

    ASSERT_TRUE(world.setStaticPose(plane, pose));
    const auto state = getState(world, plane);
    const auto shape = std::get<PlaneShape>(state.shape);
    EXPECT_NEAR(shape.normal.x, -1.0F, 1.0e-5F);
    EXPECT_NEAR(shape.normal.y, 0.0F, 1.0e-5F);
    EXPECT_NEAR(shape.offset, -2.0F, 1.0e-5F);
}

TEST(PhysicsWorld, BodyHandlesRejectForeignAndStaleValuesAfterSlotReuse)
{
    auto first = PhysicsWorld {};
    auto second = PhysicsWorld {};
    const auto stale = createBody(first, {});
    ASSERT_TRUE(first.destroyBody(stale));
    const auto replacement = createBody(first, {});
    EXPECT_NE(stale, replacement);
    EXPECT_FALSE(first.getBodyState(stale));
    EXPECT_FALSE(second.getBodyState(replacement));
    EXPECT_FALSE(first.destroyBody(stale));
    EXPECT_FALSE(second.destroyBody(replacement));
    EXPECT_TRUE(first.getBodyState(replacement));
}

TEST(PhysicsWorld, RejectsCallsFromThreadsOtherThanTheCreatingThread)
{
    auto world = PhysicsWorld {};
    auto rejected = false;
    auto worker = std::jthread {[&] {
        const auto result = world.getFixedTimeStep();
        rejected = !result && result.error().code == panda::ErrorCode::InvalidArgument;
    }};
    worker.join();
    EXPECT_TRUE(rejected);
}

TEST(PhysicsWorld, ReportsSpherePlaneContactWithAtoBNormal)
{
    auto world = PhysicsWorld {};
    ASSERT_TRUE(world.setGravity({0.0F, 0.0F, 0.0F}));
    ASSERT_TRUE(world.setFixedTimeStep(std::chrono::milliseconds {10}));
    const auto sphere = createBody(world,
                                   {
                                       .pose = {.position = {0.0F, 0.4F, 0.0F}},
                                       .linearVelocity = {0.0F, -1.0F, 0.0F}
    });
    const auto plane = createBody(world, {.type = BodyType::Static, .shape = PlaneShape {}, .restitution = 0.4F});
    ASSERT_TRUE(world.step());
    const auto contacts = world.getContacts();
    ASSERT_TRUE(contacts);
    ASSERT_EQ(contacts->size(), 1U);
    EXPECT_EQ((*contacts)[0].bodyA, sphere);
    EXPECT_EQ((*contacts)[0].bodyB, plane);
    EXPECT_LT((*contacts)[0].normal.y, -0.99F);
    EXPECT_GT((*contacts)[0].normalImpulse, 0.0F);
}

TEST(PhysicsWorld, ReportsDynamicSpherePairInStableBodyOrder)
{
    auto world = PhysicsWorld {};
    ASSERT_TRUE(world.setGravity({0.0F, 0.0F, 0.0F}));
    const auto first = createBody(world, {});
    const auto second = createBody(world, {.pose = {.position = {0.8F, 0.0F, 0.0F}}});
    const auto third = createBody(world, {.pose = {.position = {1.6F, 0.0F, 0.0F}}});
    ASSERT_TRUE(world.step());
    const auto contacts = world.getContacts();
    ASSERT_TRUE(contacts);
    ASSERT_EQ(contacts->size(), 2U);
    EXPECT_EQ((*contacts)[0].bodyA, first);
    EXPECT_EQ((*contacts)[0].bodyB, second);
    EXPECT_GT((*contacts)[0].normal.x, 0.99F);
    EXPECT_EQ((*contacts)[1].bodyA, second);
    EXPECT_EQ((*contacts)[1].bodyB, third);
}

TEST(PhysicsWorld, ReportsSphereOrientedBoxContact)
{
    auto world = PhysicsWorld {};
    ASSERT_TRUE(world.setGravity({0.0F, 0.0F, 0.0F}));
    const auto sphere = createBody(world, {.pose = {.position = {0.0F, 0.7F, 0.0F}}});
    const auto box =
        createBody(world, {.type = BodyType::Static, .shape = BoxShape {.halfExtents = {2.0F, 0.5F, 2.0F}}});
    ASSERT_TRUE(world.step());
    const auto contacts = world.getContacts();
    ASSERT_TRUE(contacts);
    ASSERT_EQ(contacts->size(), 1U);
    EXPECT_EQ((*contacts)[0].bodyA, sphere);
    EXPECT_EQ((*contacts)[0].bodyB, box);
    EXPECT_LT((*contacts)[0].normal.y, -0.99F);
}

TEST(PhysicsWorld, AppliesRestitutionAndFrictionWithinTheirBounds)
{
    auto world = PhysicsWorld {};
    ASSERT_TRUE(world.setGravity({0.0F, 0.0F, 0.0F}));
    ASSERT_TRUE(world.setFixedTimeStep(std::chrono::milliseconds {10}));
    const auto plane =
        createBody(world, {.type = BodyType::Static, .shape = PlaneShape {}, .restitution = 0.7F, .friction = 1.0F});
    const auto sphere = createBody(world,
                                   {
                                       .pose = {.position = {0.0F, 0.45F, 0.0F}},
                                       .restitution = 1.0F,
                                       .friction = 1.0F,
                                       .linearVelocity = {4.0F, -2.0F, 0.0F}
    });
    ASSERT_TRUE(world.step());
    const auto state = getState(world, sphere);
    EXPECT_GT(state.linearVelocity.y, 0.0F);
    EXPECT_LT(state.linearVelocity.x, 4.0F);
    const auto contacts = world.getContacts();
    ASSERT_TRUE(contacts);
    ASSERT_EQ(contacts->size(), 1U);
    EXPECT_GT((*contacts)[0].normalImpulse, 0.0F);
    static_cast<void>(plane);
}

TEST(PhysicsWorld, ClampsRestitutionAndFrictionInputs)
{
    auto world = PhysicsWorld {};
    ASSERT_TRUE(world.setGravity({0.0F, 0.0F, 0.0F}));
    ASSERT_TRUE(world.setFixedTimeStep(std::chrono::milliseconds {10}));
    static_cast<void>(
        createBody(world, {.type = BodyType::Static, .shape = PlaneShape {}, .restitution = -1.0F, .friction = -1.0F}));
    const auto sphere = createBody(world,
                                   {
                                       .pose = {.position = {0.0F, 0.45F, 0.0F}},
                                       .restitution = 3.0F,
                                       .friction = 0.0F,
                                       .linearVelocity = {3.0F, -2.0F, 0.0F}
    });
    ASSERT_TRUE(world.step());
    const auto state = getState(world, sphere);
    EXPECT_NEAR(state.linearVelocity.x, 3.0F, 1.0e-5F);
    EXPECT_NEAR(state.linearVelocity.y, 2.0F, 1.0e-4F);
}

TEST(PhysicsWorld, SamplesRotatingKinematicBoxSurfaceVelocity)
{
    auto world = PhysicsWorld {};
    ASSERT_TRUE(world.setGravity({0.0F, 0.0F, 0.0F}));
    ASSERT_TRUE(world.setFixedTimeStep(std::chrono::milliseconds {100}));
    const auto box =
        createBody(world, {.type = BodyType::Kinematic, .shape = BoxShape {.halfExtents = {1.0F, 0.1F, 0.1F}}});
    const auto sphere = createBody(world,
                                   {
                                       .pose = {.position = {0.0F, 1.4F, 0.0F}},
                                       .friction = 1.0F,
                                       .linearVelocity = {0.0F, -2.0F, 0.0F}
    });
    const auto target = panda::physics::Pose {
        .position = {0.1F, 0.0F, 0.0F},
        .rotation = glm::angleAxis(glm::half_pi<float>(), glm::vec3 {0.0F, 0.0F, 1.0F}
          )
    };
    ASSERT_TRUE(world.setKinematicTarget(box, target));
    ASSERT_TRUE(world.step());
    const auto state = getState(world, sphere);
    EXPECT_GT(std::abs(state.linearVelocity.x), 0.1F);
    EXPECT_GT(glm::length(getState(world, box).angularVelocity), 1.0F);
}

TEST(PhysicsWorld, PendulumHammerHeadPushesSphereAcrossThePool)
{
    auto world = PhysicsWorld {};
    ASSERT_TRUE(world.setGravity({0.0F, 0.0F, 0.0F}));
    ASSERT_TRUE(world.setFixedTimeStep(std::chrono::milliseconds {500}));
    const auto head = createBody(world,
                                 {.type = BodyType::Kinematic,
                                  .shape = BoxShape {.halfExtents = {0.85F, 0.22F, 1.8F}},
                                  .pose = pendulumHeadPose(-0.75F)});
    const auto sphere = createBody(world, {.pose = {.position = {0.51F, 0.55F, 0.51F}}});

    ASSERT_TRUE(world.setKinematicTarget(head, pendulumHeadPose(-0.2F)));
    ASSERT_TRUE(world.step());

    EXPECT_GT(getState(world, sphere).linearVelocity.x, 0.0F);
    ASSERT_TRUE(world.getContacts());
    ASSERT_EQ(world.getContacts()->size(), 1U);
    EXPECT_GT((*world.getContacts())[0].normalImpulse, 0.0F);
}

TEST(PhysicsWorld, TeleportPoliciesAndKinematicDiscontinuitiesAreExplicit)
{
    auto world = PhysicsWorld {};
    ASSERT_TRUE(world.setGravity({0.0F, 0.0F, 0.0F}));
    const auto dynamic = createBody(world,
                                    {
                                        .linearVelocity = {1.0F, 2.0F, 3.0F}
    });
    ASSERT_TRUE(world.teleport(dynamic,
                               {
                                   .position = {2.0F, 0.0F, 0.0F}
    }));
    EXPECT_EQ(getState(world, dynamic).linearVelocity, glm::vec3 {});
    ASSERT_TRUE(world.setLinearVelocity(dynamic, {1.0F, 0.0F, 0.0F}));
    ASSERT_TRUE(world.teleport(dynamic,
                               {
                                   .position = {4.0F, 0.0F, 0.0F}
    },
                               panda::physics::TeleportVelocity::Keep));
    EXPECT_EQ(getState(world, dynamic).linearVelocity.x, 1.0F);

    const auto kinematic = createBody(world, {.type = BodyType::Kinematic});
    ASSERT_TRUE(world.teleport(kinematic,
                               {
                                   .position = {10.0F, 0.0F, 0.0F}
    }));
    ASSERT_TRUE(world.step());
    EXPECT_EQ(getState(world, kinematic).linearVelocity, glm::vec3 {});
}

TEST(PhysicsWorld, FixedStepDoesNotClaimContinuousCollisionDetection)
{
    auto world = PhysicsWorld {};
    ASSERT_TRUE(world.setGravity({0.0F, 0.0F, 0.0F}));
    ASSERT_TRUE(world.setFixedTimeStep(std::chrono::milliseconds {200}));
    static_cast<void>(createBody(world, {.type = BodyType::Static, .shape = PlaneShape {}}));
    const auto sphere = createBody(world,
                                   {
                                       .pose = {.position = {0.0F, 10.0F, 0.0F}},
                                       .linearVelocity = {0.0F, -100.0F, 0.0F}
    });
    ASSERT_TRUE(world.step());
    EXPECT_LT(getState(world, sphere).pose.position.y, -0.5F);
    ASSERT_TRUE(world.getContacts());
    EXPECT_TRUE(world.getContacts()->empty());
}

TEST(PhysicsWorld, CollisionFiltersRequireBothMasksToMatch)
{
    auto world = PhysicsWorld {};
    ASSERT_TRUE(world.setGravity({0.0F, 0.0F, 0.0F}));
    const auto sphere = createBody(world, {.pose = {.position = {0.0F, 0.4F, 0.0F}}});
    const auto plane = createBody(world, {.type = BodyType::Static, .shape = PlaneShape {}});
    ASSERT_TRUE(world.step());
    ASSERT_TRUE(world.getContacts());
    ASSERT_EQ(world.getContacts()->size(), 1U);

    ASSERT_TRUE(world.setCollisionFilter(sphere, {.layer = 0x1U, .mask = 0x2U}));
    ASSERT_TRUE(world.step());
    ASSERT_TRUE(world.getContacts());
    EXPECT_TRUE(world.getContacts()->empty());

    ASSERT_TRUE(world.setCollisionFilter(sphere, {.layer = 0x1U}));
    ASSERT_TRUE(world.setCollisionFilter(plane, {.layer = 0x1U, .mask = 0x2U}));
    ASSERT_TRUE(world.step());
    ASSERT_TRUE(world.getContacts());
    EXPECT_TRUE(world.getContacts()->empty());
}
