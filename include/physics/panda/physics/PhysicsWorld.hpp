#pragma once

/// @file
/// Bounded CPU rigid-body prototype for spheres and fixed or kinematic colliders.

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <glm/ext/quaternion_float.hpp>
#include <glm/ext/vector_float3.hpp>
#include <limits>
#include <memory>
#include <panda/base/Error.hpp>
#include <span>
#include <variant>

namespace panda::physics
{
namespace detail
{
struct PhysicsWorldState;
struct PhysicsWorldIdentity;
struct BodyData;
inline constexpr auto defaultShapeDimension = 0.5F;
inline constexpr auto defaultFriction = 0.5F;
inline constexpr auto defaultGravity = glm::vec3 {0.0F, -9.81F, 0.0F};
inline constexpr auto defaultFixedTimeStep = 1.0F / 60.0F;
inline constexpr auto defaultMaximumBodyCount = std::size_t {1024};
}

/// @brief Sphere collider radius in meters.
struct SphereShape
{
    /// Radius must be finite and positive.
    float radius {detail::defaultShapeDimension};
};

/// @brief Oriented box collider half extents in meters.
struct BoxShape
{
    /// Positive local half extents; only static and kinematic boxes are supported.
    glm::vec3 halfExtents {detail::defaultShapeDimension};
};

/// @brief World-space plane with unit normal and signed offset from the origin.
struct PlaneShape
{
    /// Finite unit normal in world space.
    glm::vec3 normal {0.0F, 1.0F, 0.0F};
    /// Signed distance from the origin along normal, in meters.
    float offset {};
};

/// @brief Supported explicit collider shapes.
using ColliderShape = std::variant<SphereShape, BoxShape, PlaneShape>;

/// @brief How a body's pose is advanced.
enum class BodyType : std::uint8_t
{
    /// Physics integrates linear motion and only supports a sphere collider.
    Dynamic,
    /// Pose remains fixed until explicitly reconfigured.
    Static,
    /// Application target poses determine translation and surface velocity.
    Kinematic
};

/// @brief Position and orientation in world space.
struct Pose
{
    /// Position in meters.
    glm::vec3 position {};
    /// Finite nonzero orientation; normalized when accepted.
    glm::quat rotation {1.0F, 0.0F, 0.0F, 0.0F};
};

/// @brief Policy for the linear velocity after an explicit teleport.
enum class TeleportVelocity : std::uint8_t
{
    /// Clear dynamic linear velocity.
    Clear,
    /// Preserve dynamic linear velocity.
    Keep
};

/// @brief Symmetric collision layer and mask; both bodies must accept a pair.
struct CollisionFilter
{
    /// Collision layer bit field.
    std::uint32_t layer {1};
    /// Collision mask bit field.
    std::uint32_t mask {std::numeric_limits<std::uint32_t>::max()};
};

/// @brief Initial body properties. Dimensions are independent from visual meshes.
struct BodyDesc
{
    /// Supported authority type and shape combinations are checked on creation.
    BodyType type {BodyType::Dynamic};
    /// Explicit physical collider dimensions in meters.
    ColliderShape shape {SphereShape {}};
    /// Initial world-space pose; planes encode pose in PlaneShape.
    Pose pose {};
    /// Finite positive mass in kilograms.
    float mass {1.0F};
    /// Restitution input, clamped to [0, 1].
    float restitution {};
    /// Friction input, clamped to [0, 1].
    float friction {detail::defaultFriction};
    /// Initial finite linear velocity; used for dynamic bodies.
    glm::vec3 linearVelocity {};
    /// Symmetric collision layer and mask.
    CollisionFilter collisionFilter {};
};

/// @brief Non-owning, world-scoped identity for one body.
class Body final
{
public:
    /// @brief Creates a handle that does not resolve in any world.
    Body();

    /// @brief Compares world identity, slot and generation.
    [[nodiscard]] auto operator==(const Body& other) const noexcept -> bool;

private:
    friend class PhysicsWorld;
    friend struct detail::PhysicsWorldState;

    std::weak_ptr<const detail::PhysicsWorldIdentity> _world;
    std::size_t _slot {};
    std::uint64_t _generation {};
};

/// @brief Read-only state copied from a live body.
struct BodyState
{
    /// Authority type.
    BodyType type {BodyType::Dynamic};
    /// Current explicit collider shape.
    ColliderShape shape {SphereShape {}};
    /// Current world-space pose.
    Pose pose {};
    /// Current world-space linear velocity.
    glm::vec3 linearVelocity {};
    /// Prescribed angular velocity for a kinematic body; dynamic rotation is unsupported.
    glm::vec3 angularVelocity {};
};

/// @brief Current overlap, ordered by stable body identity; normal points from A to B.
struct Contact
{
    /// Lower stable Body slot in the reported pair.
    Body bodyA;
    /// Higher stable Body slot in the reported pair.
    Body bodyB;
    /// World-space contact point in meters.
    glm::vec3 point {};
    /// Unit normal from bodyA toward bodyB.
    glm::vec3 normal {};
    /// Nonnegative overlap depth in meters.
    float penetration {};
    /// Sum of normal impulse applied during the solver iterations.
    float normalImpulse {};
};

/// @brief Move-only CPU physics world. Calls are checked against the creating thread.
class PhysicsWorld final
{
public:
    /// Performs one complete simulation tick.
    using StepCallback = std::function<Result<void>()>;

    /// @brief Creates an empty world with gravity (0, -9.81, 0), 1/60 s steps and a 1024-body limit.
    PhysicsWorld();
    PhysicsWorld(const PhysicsWorld&) = delete;
    auto operator=(const PhysicsWorld&) -> PhysicsWorld& = delete;
    /// @brief Transfers the world and preserves handles; the moved-from object becomes invalid.
    PhysicsWorld(PhysicsWorld&& other) noexcept;
    /// @brief Releases the destination's prior world and transfers other's state.
    auto operator=(PhysicsWorld&& other) noexcept -> PhysicsWorld&;
    /// @brief Releases the world and invalidates any remaining body handles.
    ~PhysicsWorld();

    /// @brief Reports whether this object owns world state; safe after a move.
    [[nodiscard]] auto isValid() const noexcept -> bool;

    /// @brief Adds a validated body or returns InvalidArgument or ResourceExhausted.
    [[nodiscard]] auto createBody(const BodyDesc& description) -> Result<Body>;
    /// @brief Removes a live body and invalidates its handle and current contacts.
    [[nodiscard]] auto destroyBody(const Body& body) -> Result<void>;
    /// @brief Copies validated state for a live body.
    [[nodiscard]] auto getBodyState(const Body& body) const -> Result<BodyState>;
    /// @brief Replaces linear velocity for a dynamic body.
    [[nodiscard]] auto setLinearVelocity(const Body& body, glm::vec3 velocity) -> Result<void>;
    /// @brief Accumulates force for the next step on a dynamic body.
    [[nodiscard]] auto applyForce(const Body& body, glm::vec3 force) -> Result<void>;
    /// @brief Applies an instantaneous impulse to a dynamic body's linear velocity.
    [[nodiscard]] auto applyImpulse(const Body& body, glm::vec3 impulse) -> Result<void>;
    /// @brief Moves a body immediately; dynamic velocity is cleared unless Keep is selected.
    [[nodiscard]] auto teleport(const Body& body, Pose pose, TeleportVelocity velocity = TeleportVelocity::Clear)
        -> Result<void>;
    /// @brief Sets the target pose sampled for a kinematic body on the next step.
    [[nodiscard]] auto setKinematicTarget(const Body& body, Pose pose) -> Result<void>;
    /// @brief Explicitly reconfigures the pose of a static sphere, box or plane.
    [[nodiscard]] auto setStaticPose(const Body& body, Pose pose) -> Result<void>;
    /// @brief Replaces a collider shape after validating its compatibility with the body type.
    [[nodiscard]] auto setShape(const Body& body, ColliderShape shape) -> Result<void>;
    /// @brief Replaces the symmetric collision filter for a live body.
    [[nodiscard]] auto setCollisionFilter(const Body& body, CollisionFilter filter) -> Result<void>;
    /// @brief Changes world gravity to a finite vector.
    [[nodiscard]] auto setGravity(glm::vec3 gravity) -> Result<void>;
    /// @brief Changes the positive fixed step used by the next call to step().
    [[nodiscard]] auto setFixedTimeStep(std::chrono::duration<float> timeStep) -> Result<void>;
    /// @brief Changes the positive body cap, which cannot be below the current body count.
    [[nodiscard]] auto setMaximumBodyCount(std::size_t count) -> Result<void>;
    /// @brief Returns the configured fixed time step as a duration in seconds.
    [[nodiscard]] auto getFixedTimeStep() const -> Result<std::chrono::duration<float>>;
    /// @brief Sets the positive catch-up limit per update, initially five.
    [[nodiscard]] auto setMaximumStepsPerUpdate(std::size_t count) -> Result<void>;
    /// @brief Drops pending seconds without changing the current body state.
    [[nodiscard]] auto resetPendingTime() -> Result<void>;
    /// @brief Accumulates elapsed time and calls the callback once per due tick.
    /// @param elapsed Nonnegative elapsed frame time, represented as seconds.
    /// The callback runs once per due tick and must commit exactly one step.
    /// An empty callback makes the world step itself.
    /// An error before commit retains the tick. A committed tick is consumed even when
    /// later callback work fails. Callback exceptions become BackendFailure.
    [[nodiscard]] auto update(std::chrono::duration<double> elapsed, const StepCallback& step = {}) -> Result<void>;
    /// @brief Commits one tick independently of pending time. An outer error means no commit.
    [[nodiscard]] auto step() -> Result<void>;
    /// @brief Borrows contacts from the last step until the next non-const world call or destruction.
    [[nodiscard]] auto getContacts() const -> Result<std::span<const Contact>>;

private:
    [[nodiscard]] auto checkIdle() const -> Result<void>;
    [[nodiscard]] auto runScheduledStep(const StepCallback& stepCallback, double interval) -> Result<void>;
    [[nodiscard]] auto advanceStep() -> Result<void>;

    [[nodiscard]] auto checkThread() const -> Result<void>;
    [[nodiscard]] auto resolveSlot(const Body& body) const -> Result<std::size_t>;
    [[nodiscard]] auto resolve(const Body& body) -> Result<detail::BodyData*>;
    [[nodiscard]] auto resolve(const Body& body) const -> Result<const detail::BodyData*>;
    [[nodiscard]] auto makeBody(std::size_t slot) const -> Body;

    std::shared_ptr<detail::PhysicsWorldState> _state;
    bool _updating {};
    bool _callbackCommitted {};
};
}
