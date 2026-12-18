#include "Collision.hpp"

#include <cmath>
#include <glm/common.hpp>
#include <glm/ext/quaternion_common.hpp>
#include <glm/ext/vector_float3.hpp>
#include <glm/geometric.hpp>
#include <optional>
#include <panda/Overloaded.hpp>
#include <panda/physics/PhysicsWorld.hpp>
#include <variant>

namespace panda::physics::detail
{
namespace
{
constexpr auto minimumDistanceSquared = 1.0e-12F;

auto sphereSphere(float radiusA, const Pose& poseA, float radiusB, const Pose& poseB) -> std::optional<Collision>
{
    const auto delta = poseB.position - poseA.position;
    const auto distanceSquared = glm::dot(delta, delta);
    const auto radius = radiusA + radiusB;
    if (distanceSquared >= radius * radius)
    {
        return std::nullopt;
    }
    const auto distance = std::sqrt(distanceSquared);
    const auto normal = distanceSquared > minimumDistanceSquared ? delta / distance : glm::vec3 {1.0F, 0.0F, 0.0F};
    const auto pointA = poseA.position + normal * radiusA;
    const auto pointB = poseB.position - normal * radiusB;
    return Collision {.point = (pointA + pointB) * 0.5F, .normal = normal, .penetration = radius - distance};
}

auto spherePlane(float radius, const Pose& spherePose, const PlaneShape& plane) -> std::optional<Collision>
{
    const auto signedDistance = glm::dot(spherePose.position, plane.normal) - plane.offset;
    if (std::abs(signedDistance) >= radius)
    {
        return std::nullopt;
    }
    const auto side = signedDistance >= 0.0F ? 1.0F : -1.0F;
    const auto sphereToPlane = -side * plane.normal;
    const auto point = spherePose.position - plane.normal * signedDistance;
    return Collision {.point = point, .normal = sphereToPlane, .penetration = radius - std::abs(signedDistance)};
}

struct SphereBoxDetails
{
    float radius {};
    glm::vec3 halfExtents {};
    glm::vec3 localCenter {};
    glm::vec3 closestWorld {};
    glm::vec3 delta {};
    float distanceSquared {};
};

auto getSphereBoxDetails(float radius, const Pose& spherePose, const BoxShape& box, const Pose& boxPose)
    -> SphereBoxDetails
{
    const auto localCenter = glm::conjugate(boxPose.rotation) * (spherePose.position - boxPose.position);
    const auto closestWorld =
        boxPose.position + boxPose.rotation * glm::clamp(localCenter, -box.halfExtents, box.halfExtents);
    const auto delta = closestWorld - spherePose.position;
    return {.radius = radius,
            .halfExtents = box.halfExtents,
            .localCenter = localCenter,
            .closestWorld = closestWorld,
            .delta = delta,
            .distanceSquared = glm::dot(delta, delta)};
}

auto sphereBoxOutside(const SphereBoxDetails& details) -> std::optional<Collision>
{
    const auto distance = std::sqrt(details.distanceSquared);
    if (distance >= details.radius)
    {
        return std::nullopt;
    }
    return Collision {.point = details.closestWorld,
                      .normal = details.delta / distance,
                      .penetration = details.radius - distance};
}

auto sphereBoxInside(const Pose& boxPose, const SphereBoxDetails& details) -> Collision
{
    const auto margins = details.halfExtents - glm::abs(details.localCenter);
    auto axis = 0;
    if (margins.y < margins.x)
    {
        axis = 1;
    }
    if (margins.z < margins[axis])
    {
        axis = 2;
    }
    auto localOutward = glm::vec3 {};
    localOutward[axis] = details.localCenter[axis] >= 0.0F ? 1.0F : -1.0F;
    const auto outward = boxPose.rotation * localOutward;
    const auto facePoint = boxPose.position + boxPose.rotation * (details.localCenter + localOutward * margins[axis]);
    return {.point = facePoint, .normal = -outward, .penetration = details.radius + margins[axis]};
}

auto sphereBox(float radius, const Pose& spherePose, const BoxShape& box, const Pose& boxPose)
    -> std::optional<Collision>
{
    const auto details = getSphereBoxDetails(radius, spherePose, box, boxPose);
    return details.distanceSquared > minimumDistanceSquared ? sphereBoxOutside(details)
                                                            : sphereBoxInside(boxPose, details);
}

auto aabbHalfExtents(const ColliderShape& shape, const Pose& pose) -> glm::vec3
{
    if (const auto* sphere = std::get_if<SphereShape>(&shape))
    {
        return glm::vec3 {sphere->radius};
    }
    const auto box = std::get<BoxShape>(shape).halfExtents;
    return glm::abs(pose.rotation * glm::vec3 {box.x, 0.0F, 0.0F}) +
           glm::abs(pose.rotation * glm::vec3 {0.0F, box.y, 0.0F}) +
           glm::abs(pose.rotation * glm::vec3 {0.0F, 0.0F, box.z});
}

struct Aabb
{
    glm::vec3 minimum {};
    glm::vec3 maximum {};
};

auto aabb(const ColliderShape& shape, const Pose& pose) -> Aabb
{
    const auto halfExtents = aabbHalfExtents(shape, pose);
    return {.minimum = pose.position - halfExtents, .maximum = pose.position + halfExtents};
}

auto reverseNormal(std::optional<Collision> collision) -> std::optional<Collision>
{
    if (collision)
    {
        collision->normal = -collision->normal;
    }
    return collision;
}
}

auto collide(const ColliderShape& shapeA, const Pose& poseA, const ColliderShape& shapeB, const Pose& poseB)
    -> std::optional<Collision>
{
    return std::visit(::panda::detail::Overloaded {
                          [&](const SphereShape& sphereA, const SphereShape& sphereB) {
                              return sphereSphere(sphereA.radius, poseA, sphereB.radius, poseB);
                          },
                          [&](const SphereShape& sphere, const BoxShape& box) {
                              return sphereBox(sphere.radius, poseA, box, poseB);
                          },
                          [&](const SphereShape& sphere, const PlaneShape& plane) {
                              return spherePlane(sphere.radius, poseA, plane);
                          },
                          [&](const BoxShape& box, const SphereShape& sphere) {
                              return reverseNormal(sphereBox(sphere.radius, poseB, box, poseA));
                          },
                          [&](const PlaneShape& plane, const SphereShape& sphere) {
                              return reverseNormal(spherePlane(sphere.radius, poseB, plane));
                          },
                          [](const auto&, const auto&) -> std::optional<Collision> {
                              return std::nullopt;
                          },
                      },
                      shapeA,
                      shapeB);
}

auto overlaps(const ColliderShape& shapeA, const Pose& poseA, const ColliderShape& shapeB, const Pose& poseB) -> bool
{
    if (std::holds_alternative<PlaneShape>(shapeA) || std::holds_alternative<PlaneShape>(shapeB))
    {
        return true;
    }
    const auto boundsA = aabb(shapeA, poseA);
    const auto boundsB = aabb(shapeB, poseB);
    return boundsA.minimum.x <= boundsB.maximum.x && boundsA.maximum.x >= boundsB.minimum.x &&
           boundsA.minimum.y <= boundsB.maximum.y && boundsA.maximum.y >= boundsB.minimum.y &&
           boundsA.minimum.z <= boundsB.maximum.z && boundsA.maximum.z >= boundsB.minimum.z;
}
}
