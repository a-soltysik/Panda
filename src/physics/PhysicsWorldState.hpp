#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <panda/physics/PhysicsWorld.hpp>
#include <thread>
#include <vector>

namespace panda::physics::detail
{
struct PhysicsWorldIdentity final
{
};

struct BodyData
{
    BodyType type {BodyType::Dynamic};
    ColliderShape shape {SphereShape {}};
    Pose pose {};
    float mass {1.0F};
    float restitution {};
    float friction {defaultFriction};
    glm::vec3 linearVelocity {};
    glm::vec3 angularVelocity {};
    glm::vec3 force {};
    CollisionFilter collisionFilter {};
    std::optional<Pose> kinematicTarget;
    bool teleported {};
};

struct BodySlot
{
    std::uint64_t generation {1};
    std::optional<BodyData> data;
};

struct PhysicsWorldState final
{
    std::shared_ptr<const PhysicsWorldIdentity> identity {std::make_shared<PhysicsWorldIdentity>()};
    std::thread::id ownerThread {std::this_thread::get_id()};
    glm::vec3 gravity {defaultGravity};
    float fixedTimeStep {defaultFixedTimeStep};
    double pendingSeconds {};
    std::size_t maximumStepsPerUpdate {5};
    std::size_t maximumBodyCount {defaultMaximumBodyCount};
    std::size_t bodyCount {};
    std::vector<BodySlot> slots;
    std::vector<std::size_t> freeSlots;
    std::vector<Contact> contacts;
};
}
