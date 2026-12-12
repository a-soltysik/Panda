#pragma once

#include <glm/ext/vector_float3.hpp>
#include <optional>
#include <panda/physics/PhysicsWorld.hpp>

namespace panda::physics::detail
{
struct Collision
{
    glm::vec3 point {};
    glm::vec3 normal {};
    float penetration {};
};

[[nodiscard]] auto collide(const ColliderShape& shapeA,
                           const Pose& poseA,
                           const ColliderShape& shapeB,
                           const Pose& poseB) -> std::optional<Collision>;
[[nodiscard]] auto overlaps(const ColliderShape& shapeA,
                            const Pose& poseA,
                            const ColliderShape& shapeB,
                            const Pose& poseB) -> bool;
}
