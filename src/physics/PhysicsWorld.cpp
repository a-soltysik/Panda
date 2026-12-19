#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <glm/ext/quaternion_common.hpp>
#include <glm/ext/quaternion_float.hpp>
#include <glm/ext/quaternion_geometric.hpp>
#include <glm/ext/vector_float3.hpp>
#include <glm/geometric.hpp>
#include <limits>
#include <memory>
#include <optional>
#include <panda/Overloaded.hpp>
#include <panda/base/Error.hpp>
#include <panda/diagnostics/Assert.hpp>
#include <panda/physics/PhysicsWorld.hpp>
#include <span>
#include <string>
#include <thread>
#include <utility>
#include <variant>
#include <vector>

#include "Collision.hpp"
#include "Math.hpp"
#include "PhysicsWorldState.hpp"

namespace panda::physics
{
namespace
{
constexpr auto solverIterations = 4;
constexpr auto positionalSlop = 0.005F;
constexpr auto positionalPercent = 0.2F;
constexpr auto maximumPositionCorrection = 0.2F;
constexpr auto restitutionThreshold = 1.0F;

auto invalid(std::string message) -> Error
{
    return makeError(ErrorCode::InvalidArgument, std::move(message));
}

auto bodyData(std::optional<detail::BodyData>& data) -> detail::BodyData*
{
    if (!data)
    {
        return nullptr;
    }
    return &data.value();
}

auto bodyData(const std::optional<detail::BodyData>& data) -> const detail::BodyData*
{
    if (!data)
    {
        return nullptr;
    }
    return &data.value();
}

auto normalize(Pose& pose) -> bool
{
    const auto lengthSquared = glm::dot(pose.rotation, pose.rotation);
    if (!panda::detail::isFinite(pose.position) || !panda::detail::isFinite(pose.rotation) ||
        !std::isfinite(lengthSquared) || lengthSquared < 1.0e-12F)
    {
        return false;
    }
    pose.rotation = glm::normalize(pose.rotation);
    return true;
}

auto validateShape(const ColliderShape& shape, BodyType type) -> bool
{
    return std::visit(
        ::panda::detail::Overloaded {[](const SphereShape& value) {
                                         return std::isfinite(value.radius) && value.radius > 0.0F;
                                     },
                                     [type](const BoxShape& value) {
                                         return panda::detail::isFinite(value.halfExtents) &&
                                                value.halfExtents.x > 0.0F && value.halfExtents.y > 0.0F &&
                                                value.halfExtents.z > 0.0F && type != BodyType::Dynamic;
                                     },
                                     [type](const PlaneShape& value) {
                                         const auto normalLength = glm::length(value.normal);
                                         return type == BodyType::Static && panda::detail::isFinite(value.normal) &&
                                                std::isfinite(value.offset) && std::abs(normalLength - 1.0F) <= 1.0e-4F;
                                     }},
        shape);
}

auto validBodyType(BodyType type) -> bool
{
    return type == BodyType::Dynamic || type == BodyType::Static || type == BodyType::Kinematic;
}

auto planePoseIsIdentity(const Pose& pose) -> bool;

auto validateDescription(const BodyDesc& description, Pose& pose) -> bool
{
    if (!validBodyType(description.type) || !normalize(pose) || !validateShape(description.shape, description.type) ||
        !std::isfinite(description.mass) || description.mass <= 0.0F || !std::isfinite(description.restitution) ||
        !std::isfinite(description.friction) || !panda::detail::isFinite(description.linearVelocity))
    {
        return false;
    }
    if (description.type == BodyType::Dynamic && 1.0F / description.mass > std::numeric_limits<float>::max() * 0.25F)
    {
        return false;
    }
    return !std::holds_alternative<PlaneShape>(description.shape) || planePoseIsIdentity(pose);
}

auto clampCoefficient(float value) -> float
{
    return std::clamp(value, 0.0F, 1.0F);
}

auto inverseMass(const detail::BodyData& body) -> float
{
    return body.type == BodyType::Dynamic ? 1.0F / body.mass : 0.0F;
}

auto angularVelocity(const glm::quat& sourceRotation, const glm::quat& targetRotation, float seconds) -> glm::vec3
{
    auto target = targetRotation;
    if (glm::dot(sourceRotation, target) < 0.0F)
    {
        target = -target;
    }
    const auto delta = glm::normalize(target * glm::conjugate(sourceRotation));
    const auto halfAngle = std::acos(std::clamp(delta.w, -1.0F, 1.0F));
    const auto sine = std::sin(halfAngle);
    if (std::abs(sine) < 1.0e-6F)
    {
        return {};
    }
    return glm::vec3 {delta.x, delta.y, delta.z} * (2.0F * halfAngle / (sine * seconds));
}

auto velocityAt(const detail::BodyData& body, glm::vec3 point) -> glm::vec3
{
    if (body.type == BodyType::Kinematic)
    {
        return body.linearVelocity + glm::cross(body.angularVelocity, point - body.pose.position);
    }
    return body.type == BodyType::Dynamic ? body.linearVelocity : glm::vec3 {};
}

struct BodyPair
{
    std::size_t slotA {};
    std::size_t slotB {};
    detail::BodyData* bodyA {};
    detail::BodyData* bodyB {};
};

struct SolverContact
{
    Contact contact;
    BodyPair bodies;
    float inverseMassSum {};
    float bounceVelocity {};
    float accumulatedNormalImpulse {};
    glm::vec3 accumulatedFrictionImpulse {};
};

void applySolverImpulse(detail::BodyData& bodyA, detail::BodyData& bodyB, glm::vec3 impulse)
{
    bodyA.linearVelocity -= impulse * inverseMass(bodyA);
    bodyB.linearVelocity += impulse * inverseMass(bodyB);
}

auto planePoseIsIdentity(const Pose& pose) -> bool
{
    return glm::length(pose.position) <= 1.0e-6F && std::abs(std::abs(pose.rotation.w) - 1.0F) <= 1.0e-5F &&
           std::abs(pose.rotation.x) <= 1.0e-5F && std::abs(pose.rotation.y) <= 1.0e-5F &&
           std::abs(pose.rotation.z) <= 1.0e-5F;
}

auto planeAt(const Pose& pose) -> PlaneShape
{
    const auto normal = pose.rotation * glm::vec3 {0.0F, 1.0F, 0.0F};
    return {.normal = normal, .offset = glm::dot(normal, pose.position)};
}

auto makeBodyData(const BodyDesc& description, Pose pose) -> detail::BodyData
{
    return {.type = description.type,
            .shape = description.shape,
            .pose = pose,
            .mass = description.mass,
            .restitution = clampCoefficient(description.restitution),
            .friction = clampCoefficient(description.friction),
            .linearVelocity = description.type == BodyType::Dynamic ? description.linearVelocity : glm::vec3 {},
            .collisionFilter = description.collisionFilter,
            .kinematicTarget = std::nullopt,
            .teleported = false};
}

auto addBody(detail::PhysicsWorldState& state, const BodyDesc& description, Pose pose) -> Result<std::size_t>
{
    if (state.bodyCount >= state.maximumBodyCount)
    {
        return std::unexpected(makeError(ErrorCode::ResourceExhausted, "PhysicsWorld body limit has been reached"));
    }
    const auto slotIndex = state.freeSlots.empty() ? state.slots.size() : state.freeSlots.back();
    if (state.freeSlots.empty())
    {
        state.slots.emplace_back();
    }
    else
    {
        state.freeSlots.pop_back();
    }
    state.slots.at(slotIndex).data = makeBodyData(description, pose);
    ++state.bodyCount;
    state.contacts.clear();
    return slotIndex;
}

auto dynamicStepIsFinite(const detail::BodyData& body, glm::vec3 gravity, float seconds) -> bool
{
    const auto velocity = body.linearVelocity + (gravity + body.force / body.mass) * seconds;
    return panda::detail::isFinite(velocity) && panda::detail::isFinite(body.pose.position + velocity * seconds);
}

auto kinematicStepIsFinite(const detail::BodyData& body, float seconds) -> bool
{
    if (!body.kinematicTarget)
    {
        return true;
    }
    const auto velocity = (body.kinematicTarget->position - body.pose.position) / seconds;
    const auto angular = angularVelocity(body.pose.rotation, body.kinematicTarget->rotation, seconds);
    return panda::detail::isFinite(velocity) && panda::detail::isFinite(angular);
}

auto bodyStepIsFinite(const detail::BodyData& body, glm::vec3 gravity, float seconds) -> bool
{
    if (body.type == BodyType::Dynamic)
    {
        return dynamicStepIsFinite(body, gravity, seconds);
    }
    return body.type != BodyType::Kinematic || kinematicStepIsFinite(body, seconds);
}

class ScopedFlag final
{
public:
    explicit ScopedFlag(bool& flag)
        : _flag {flag}
    {
        _flag = true;
    }

    ~ScopedFlag()
    {
        _flag = false;
    }

    ScopedFlag(const ScopedFlag&) = delete;
    auto operator=(const ScopedFlag&) -> ScopedFlag& = delete;
    ScopedFlag(ScopedFlag&&) = delete;
    auto operator=(ScopedFlag&&) -> ScopedFlag& = delete;

private:
    bool& _flag;
};

auto moveWorldState(std::shared_ptr<detail::PhysicsWorldState>& state, bool updating)
    -> std::shared_ptr<detail::PhysicsWorldState>
{
    expect(!updating, "Cannot move a PhysicsWorld during an update");
    return std::move(state);
}

auto invokeStepCallback(const PhysicsWorld::StepCallback& callback) -> Result<void>
{
    try
    {
        return callback();
    }
    catch (...)
    {
        return std::unexpected(makeError(ErrorCode::BackendFailure, "Physics step callback threw an exception"));
    }
}

auto validateStep(const detail::PhysicsWorldState& state) -> Result<void>
{
    const auto seconds = state.fixedTimeStep;
    if (std::ranges::any_of(state.slots, [&state, seconds](const auto& slot) {
            return slot.data && !bodyStepIsFinite(*slot.data, state.gravity, seconds);
        }))
    {
        return std::unexpected(invalid("Physics step would produce a non-finite body state"));
    }
    return {};
}

void advanceKinematicBody(detail::BodyData& body, float seconds)
{
    if (body.teleported)
    {
        body.teleported = false;
        body.linearVelocity = {};
        body.angularVelocity = {};
    }
    else if (body.kinematicTarget)
    {
        body.linearVelocity = (body.kinematicTarget->position - body.pose.position) / seconds;
        body.angularVelocity = angularVelocity(body.pose.rotation, body.kinematicTarget->rotation, seconds);
        body.pose = *body.kinematicTarget;
        body.kinematicTarget.reset();
    }
    else
    {
        body.linearVelocity = {};
        body.angularVelocity = {};
    }
}

void advanceDynamicBody(detail::BodyData& body, glm::vec3 gravity, float seconds)
{
    body.linearVelocity += (gravity + body.force / body.mass) * seconds;
    body.pose.position += body.linearVelocity * seconds;
    body.force = {};
    body.teleported = false;
}

void advanceBodies(detail::PhysicsWorldState& state)
{
    for (auto& slot : state.slots)
    {
        if (!slot.data)
        {
            continue;
        }
        auto& body = *slot.data;
        if (body.type == BodyType::Kinematic)
        {
            advanceKinematicBody(body, state.fixedTimeStep);
        }
        else if (body.type == BodyType::Dynamic)
        {
            advanceDynamicBody(body, state.gravity, state.fixedTimeStep);
        }
    }
}

auto acceptsCollision(const detail::BodyData& firstBody, const detail::BodyData& secondBody) -> bool
{
    return (firstBody.type == BodyType::Dynamic || secondBody.type == BodyType::Dynamic) &&
           (firstBody.collisionFilter.mask & secondBody.collisionFilter.layer) != 0 &&
           (secondBody.collisionFilter.mask & firstBody.collisionFilter.layer) != 0 &&
           detail::overlaps(firstBody.shape, firstBody.pose, secondBody.shape, secondBody.pose);
}

auto createSolverContact(const BodyPair& bodies, const detail::Collision& collision) -> std::optional<SolverContact>
{
    const auto& bodyA = *bodies.bodyA;
    const auto& bodyB = *bodies.bodyB;
    const auto inverseSum = inverseMass(bodyA) + inverseMass(bodyB);
    if (inverseSum <= 0.0F)
    {
        return std::nullopt;
    }
    auto contact = Contact {.bodyA = {},
                            .bodyB = {},
                            .point = collision.point,
                            .normal = collision.normal,
                            .penetration = collision.penetration};
    const auto relativeVelocity = velocityAt(bodyB, contact.point) - velocityAt(bodyA, contact.point);
    const auto normalVelocity = glm::dot(relativeVelocity, contact.normal);
    const auto restitution = std::max(bodyA.restitution, bodyB.restitution);
    const auto bounce = normalVelocity < -restitutionThreshold ? -restitution * normalVelocity : 0.0F;
    return SolverContact {.contact = std::move(contact),
                          .bodies = bodies,
                          .inverseMassSum = inverseSum,
                          .bounceVelocity = bounce};
}

auto makeSolverContact(detail::PhysicsWorldState& state, std::size_t indexA, std::size_t indexB)
    -> std::optional<SolverContact>
{
    auto* bodyA = bodyData(state.slots.at(indexA).data);
    auto* bodyB = bodyData(state.slots.at(indexB).data);
    if (bodyA == nullptr || bodyB == nullptr)
    {
        return std::nullopt;
    }
    if (!acceptsCollision(*bodyA, *bodyB))
    {
        return std::nullopt;
    }
    const auto collision = detail::collide(bodyA->shape, bodyA->pose, bodyB->shape, bodyB->pose);
    if (!collision)
    {
        return std::nullopt;
    }
    return createSolverContact({.slotA = indexA, .slotB = indexB, .bodyA = bodyA, .bodyB = bodyB}, *collision);
}

void detectContactsForBody(detail::PhysicsWorldState& state, std::size_t indexA, std::vector<SolverContact>& contacts)
{
    for (auto indexB = indexA + 1; indexB < state.slots.size(); ++indexB)
    {
        if (auto contact = makeSolverContact(state, indexA, indexB))
        {
            contacts.push_back(*contact);
        }
    }
}

auto detectContacts(detail::PhysicsWorldState& state) -> std::vector<SolverContact>
{
    auto contacts = std::vector<SolverContact> {};
    for (auto indexA = std::size_t {}; indexA < state.slots.size(); ++indexA)
    {
        if (state.slots.at(indexA).data)
        {
            detectContactsForBody(state, indexA, contacts);
        }
    }
    return contacts;
}

void solveNormalImpulse(detail::BodyData& bodyA, detail::BodyData& bodyB, SolverContact& contact)
{
    const auto relativeVelocity = velocityAt(bodyB, contact.contact.point) - velocityAt(bodyA, contact.contact.point);
    const auto normalVelocity = glm::dot(relativeVelocity, contact.contact.normal);
    const auto change = (contact.bounceVelocity - normalVelocity) / contact.inverseMassSum;
    const auto accumulated = std::max(contact.accumulatedNormalImpulse + change, 0.0F);
    const auto applied = accumulated - contact.accumulatedNormalImpulse;
    contact.accumulatedNormalImpulse = accumulated;
    applySolverImpulse(bodyA, bodyB, contact.contact.normal * applied);
}

void solveFrictionImpulse(detail::BodyData& bodyA, detail::BodyData& bodyB, SolverContact& contact)
{
    const auto relativeVelocity = velocityAt(bodyB, contact.contact.point) - velocityAt(bodyA, contact.contact.point);
    const auto tangentVelocity =
        relativeVelocity - contact.contact.normal * glm::dot(relativeVelocity, contact.contact.normal);
    const auto tangentLength = glm::length(tangentVelocity);
    if (tangentLength <= 1.0e-6F)
    {
        return;
    }
    const auto tangent = tangentVelocity / tangentLength;
    auto impulse = contact.accumulatedFrictionImpulse - tangent * (tangentLength / contact.inverseMassSum);
    const auto maximum = std::sqrt(bodyA.friction * bodyB.friction) * contact.accumulatedNormalImpulse;
    const auto length = glm::length(impulse);
    if (length > maximum && length > 0.0F)
    {
        impulse *= maximum / length;
    }
    applySolverImpulse(bodyA, bodyB, impulse - contact.accumulatedFrictionImpulse);
    contact.accumulatedFrictionImpulse = impulse;
}

void solveContacts(std::vector<SolverContact>& contacts)
{
    for (auto iteration = 0; iteration < solverIterations; ++iteration)
    {
        for (auto& contact : contacts)
        {
            auto& bodyA = *contact.bodies.bodyA;
            auto& bodyB = *contact.bodies.bodyB;
            solveNormalImpulse(bodyA, bodyB, contact);
            solveFrictionImpulse(bodyA, bodyB, contact);
        }
    }
}

void finishContact(SolverContact& contact)
{
    auto& bodyA = *contact.bodies.bodyA;
    auto& bodyB = *contact.bodies.bodyB;
    const auto correction = std::min(std::max(contact.contact.penetration - positionalSlop, 0.0F) * positionalPercent,
                                     maximumPositionCorrection);
    bodyA.pose.position -= contact.contact.normal * (correction * inverseMass(bodyA) / contact.inverseMassSum);
    bodyB.pose.position += contact.contact.normal * (correction * inverseMass(bodyB) / contact.inverseMassSum);
    contact.contact.normalImpulse = contact.accumulatedNormalImpulse;
}
}

Body::Body() = default;

auto Body::operator==(const Body& other) const noexcept -> bool
{
    const auto sameWorld = !_world.owner_before(other._world) && !other._world.owner_before(_world);
    return sameWorld && _slot == other._slot && _generation == other._generation;
}

auto PhysicsWorld::checkThread() const -> Result<void>
{
    expect(_state != nullptr, "Cannot use a moved-from PhysicsWorld");
    if (std::this_thread::get_id() != _state->ownerThread)
    {
        return std::unexpected(invalid("PhysicsWorld calls must use the creating thread"));
    }
    return {};
}

auto PhysicsWorld::resolve(const Body& body) -> Result<detail::BodyData*>
{
    const auto slot = resolveSlot(body);
    if (!slot)
    {
        return std::unexpected(slot.error());
    }
    return bodyData(_state->slots.at(*slot).data);
}

auto PhysicsWorld::resolve(const Body& body) const -> Result<const detail::BodyData*>
{
    const auto slot = resolveSlot(body);
    if (!slot)
    {
        return std::unexpected(slot.error());
    }
    const auto& data = _state->slots.at(*slot).data;
    return bodyData(data);
}

auto PhysicsWorld::resolveSlot(const Body& body) const -> Result<std::size_t>
{
    if (auto checked = checkThread(); !checked)
    {
        return std::unexpected(checked.error());
    }
    if (body._world.lock() != _state->identity || body._slot >= _state->slots.size())
    {
        return std::unexpected(invalid("Body does not belong to this live PhysicsWorld"));
    }
    const auto& slot = _state->slots.at(body._slot);
    const auto* data = bodyData(slot.data);
    if (data == nullptr || slot.generation != body._generation)
    {
        return std::unexpected(invalid("Body handle is stale"));
    }
    return body._slot;
}

auto PhysicsWorld::makeBody(std::size_t slotIndex) const -> Body
{
    auto body = Body {};
    body._world = _state->identity;
    body._slot = slotIndex;
    body._generation = _state->slots.at(slotIndex).generation;
    return body;
}

PhysicsWorld::PhysicsWorld()
    : _state {std::make_shared<detail::PhysicsWorldState>()}
{
}

PhysicsWorld::PhysicsWorld(PhysicsWorld&& other) noexcept
    : _state {moveWorldState(other._state, other._updating)}
{
}

auto PhysicsWorld::operator=(PhysicsWorld&& other) noexcept -> PhysicsWorld&
{
    if (this != &other)
    {
        expect(!_updating, "Cannot replace a PhysicsWorld during an update");
        expect(!other._updating, "Cannot move a PhysicsWorld during an update");
        _state = std::move(other._state);
    }
    return *this;
}

PhysicsWorld::~PhysicsWorld()
{
    expect(!_updating, "Cannot destroy a PhysicsWorld during an update");
}

auto PhysicsWorld::isValid() const noexcept -> bool
{
    return _state != nullptr;
}

auto PhysicsWorld::createBody(const BodyDesc& description) -> Result<Body>
{
    if (auto check = checkThread(); !check)
    {
        return std::unexpected(check.error());
    }
    auto pose = description.pose;
    if (!validateDescription(description, pose))
    {
        return std::unexpected(invalid("Body description has an unsupported type, shape, pose, or physical value"));
    }
    auto slot = addBody(*_state, description, pose);
    if (!slot)
    {
        return std::unexpected(slot.error());
    }
    return makeBody(*slot);
}

auto PhysicsWorld::destroyBody(const Body& body) -> Result<void>
{
    auto resolved = resolve(body);
    if (!resolved)
    {
        return std::unexpected(resolved.error());
    }
    auto& slot = _state->slots.at(body._slot);
    slot.data.reset();
    --_state->bodyCount;
    if (slot.generation != std::numeric_limits<std::uint64_t>::max())
    {
        ++slot.generation;
        _state->freeSlots.push_back(body._slot);
    }
    _state->contacts.clear();
    return {};
}

auto PhysicsWorld::getBodyState(const Body& body) const -> Result<BodyState>
{
    const auto resolved = resolve(body);
    if (!resolved)
    {
        return std::unexpected(resolved.error());
    }
    const auto& data = **resolved;
    return BodyState {.type = data.type,
                      .shape = data.shape,
                      .pose = data.pose,
                      .linearVelocity = data.linearVelocity,
                      .angularVelocity = data.angularVelocity};
}

auto PhysicsWorld::setLinearVelocity(const Body& body, glm::vec3 velocity) -> Result<void>
{
    auto resolved = resolve(body);
    if (!resolved)
    {
        return std::unexpected(resolved.error());
    }
    if ((*resolved)->type != BodyType::Dynamic || !panda::detail::isFinite(velocity))
    {
        return std::unexpected(invalid("Linear velocity requires a dynamic body and finite values"));
    }
    (*resolved)->linearVelocity = velocity;
    _state->contacts.clear();
    return {};
}

auto PhysicsWorld::applyForce(const Body& body, glm::vec3 force) -> Result<void>
{
    auto resolved = resolve(body);
    if (!resolved)
    {
        return std::unexpected(resolved.error());
    }
    if ((*resolved)->type != BodyType::Dynamic || !panda::detail::isFinite(force))
    {
        return std::unexpected(invalid("Force requires a dynamic body and finite values"));
    }
    const auto accumulatedForce = (*resolved)->force + force;
    if (!panda::detail::isFinite(accumulatedForce))
    {
        return std::unexpected(invalid("Accumulated force is not representable"));
    }
    (*resolved)->force = accumulatedForce;
    _state->contacts.clear();
    return {};
}

auto PhysicsWorld::applyImpulse(const Body& body, glm::vec3 impulse) -> Result<void>
{
    auto resolved = resolve(body);
    if (!resolved)
    {
        return std::unexpected(resolved.error());
    }
    if ((*resolved)->type != BodyType::Dynamic || !panda::detail::isFinite(impulse))
    {
        return std::unexpected(invalid("Impulse requires a dynamic body and finite values"));
    }
    const auto velocity = (*resolved)->linearVelocity + impulse / (*resolved)->mass;
    if (!panda::detail::isFinite(velocity))
    {
        return std::unexpected(invalid("Impulse would produce a non-finite velocity"));
    }
    (*resolved)->linearVelocity = velocity;
    _state->contacts.clear();
    return {};
}

auto PhysicsWorld::teleport(const Body& body, Pose pose, TeleportVelocity velocity) -> Result<void>
{
    auto resolved = resolve(body);
    if (!resolved)
    {
        return std::unexpected(resolved.error());
    }
    if (!normalize(pose) || (*resolved)->type == BodyType::Static)
    {
        return std::unexpected(invalid("Teleport requires a valid pose and a dynamic or kinematic body"));
    }
    auto& data = **resolved;
    data.pose = pose;
    data.kinematicTarget.reset();
    data.angularVelocity = {};
    if (data.type == BodyType::Dynamic && velocity == TeleportVelocity::Clear)
    {
        data.linearVelocity = {};
    }
    if (data.type == BodyType::Kinematic)
    {
        data.linearVelocity = {};
    }
    data.teleported = true;
    _state->contacts.clear();
    return {};
}

auto PhysicsWorld::setKinematicTarget(const Body& body, Pose pose) -> Result<void>
{
    auto resolved = resolve(body);
    if (!resolved)
    {
        return std::unexpected(resolved.error());
    }
    if ((*resolved)->type != BodyType::Kinematic || !normalize(pose))
    {
        return std::unexpected(invalid("Kinematic target requires a kinematic body and valid pose"));
    }
    (*resolved)->kinematicTarget = pose;
    (*resolved)->teleported = false;
    _state->contacts.clear();
    return {};
}

auto PhysicsWorld::setStaticPose(const Body& body, Pose pose) -> Result<void>
{
    auto resolved = resolve(body);
    if (!resolved)
    {
        return std::unexpected(resolved.error());
    }
    if ((*resolved)->type != BodyType::Static || !normalize(pose))
    {
        return std::unexpected(invalid("Static pose reconfiguration requires a static body and valid pose"));
    }
    auto& data = **resolved;
    if (std::holds_alternative<PlaneShape>(data.shape))
    {
        data.shape = planeAt(pose);
    }
    data.pose = pose;
    _state->contacts.clear();
    return {};
}

auto PhysicsWorld::setShape(const Body& body, ColliderShape shape) -> Result<void>
{
    auto resolved = resolve(body);
    if (!resolved)
    {
        return std::unexpected(resolved.error());
    }
    if (!validateShape(shape, (*resolved)->type) ||
        (std::holds_alternative<PlaneShape>(shape) && !planePoseIsIdentity((*resolved)->pose)))
    {
        return std::unexpected(invalid("Collider shape is invalid or unsupported for this body type"));
    }
    (*resolved)->shape = shape;
    _state->contacts.clear();
    return {};
}

auto PhysicsWorld::setCollisionFilter(const Body& body, CollisionFilter filter) -> Result<void>
{
    auto resolved = resolve(body);
    if (!resolved)
    {
        return std::unexpected(resolved.error());
    }
    (*resolved)->collisionFilter = filter;
    _state->contacts.clear();
    return {};
}

auto PhysicsWorld::setGravity(glm::vec3 gravity) -> Result<void>
{
    if (auto check = checkThread(); !check)
    {
        return std::unexpected(check.error());
    }
    if (!panda::detail::isFinite(gravity))
    {
        return std::unexpected(invalid("Gravity must be finite"));
    }
    _state->gravity = gravity;
    _state->contacts.clear();
    return {};
}

auto PhysicsWorld::setFixedTimeStep(std::chrono::duration<float> timeStep) -> Result<void>
{
    if (auto check = checkIdle(); !check)
    {
        return std::unexpected(check.error());
    }
    const auto seconds = timeStep.count();
    if (!std::isfinite(seconds) || seconds <= 0.0F)
    {
        return std::unexpected(invalid("Fixed time step must be positive and finite"));
    }
    _state->fixedTimeStep = seconds;
    _state->contacts.clear();
    return {};
}

auto PhysicsWorld::setMaximumBodyCount(std::size_t count) -> Result<void>
{
    if (auto check = checkThread(); !check)
    {
        return std::unexpected(check.error());
    }
    if (count == 0 || count < _state->bodyCount)
    {
        return std::unexpected(invalid("Body limit must be positive and at least the current body count"));
    }
    _state->maximumBodyCount = count;
    _state->contacts.clear();
    return {};
}

auto PhysicsWorld::getFixedTimeStep() const -> Result<std::chrono::duration<float>>
{
    if (auto check = checkThread(); !check)
    {
        return std::unexpected(check.error());
    }
    return std::chrono::duration<float> {_state->fixedTimeStep};
}

auto PhysicsWorld::checkIdle() const -> Result<void>
{
    if (auto checked = checkThread(); !checked)
    {
        return checked;
    }
    if (_updating)
    {
        return std::unexpected(invalid("Cannot reconfigure the physics clock during an update"));
    }
    return {};
}

auto PhysicsWorld::setMaximumStepsPerUpdate(std::size_t count) -> Result<void>
{
    if (auto checked = checkIdle(); !checked)
    {
        return checked;
    }
    if (count == 0)
    {
        return std::unexpected(invalid("Fixed-step update limit must be nonzero"));
    }
    _state->maximumStepsPerUpdate = count;
    return {};
}

auto PhysicsWorld::resetPendingTime() -> Result<void>
{
    if (auto checked = checkIdle(); !checked)
    {
        return checked;
    }
    _state->pendingSeconds = 0.0;
    return {};
}

auto PhysicsWorld::update(std::chrono::duration<double> elapsed, const StepCallback& stepCallback) -> Result<void>
{
    if (auto checked = checkIdle(); !checked)
    {
        return checked;
    }
    const auto elapsedSeconds = elapsed.count();
    if (!std::isfinite(elapsedSeconds) || elapsedSeconds < 0.0 ||
        !std::isfinite(_state->pendingSeconds + elapsedSeconds))
    {
        return std::unexpected(invalid("Accumulated time must be finite and elapsed seconds nonnegative"));
    }
    const auto updating = ScopedFlag {_updating};
    _state->pendingSeconds += elapsedSeconds;
    const auto interval = static_cast<double>(_state->fixedTimeStep);
    auto remaining = _state->maximumStepsPerUpdate;
    while (remaining > 0 && _state->pendingSeconds >= interval)
    {
        if (auto result = runScheduledStep(stepCallback, interval); !result)
        {
            return result;
        }
        --remaining;
    }
    return {};
}

auto PhysicsWorld::runScheduledStep(const StepCallback& stepCallback, double interval) -> Result<void>
{
    _callbackCommitted = false;
    auto result = stepCallback ? invokeStepCallback(stepCallback) : step();
    if (_callbackCommitted)
    {
        _state->pendingSeconds -= interval;
    }
    if (!result)
    {
        return result;
    }
    if (!_callbackCommitted)
    {
        return std::unexpected(invalid("Physics update callback did not commit a step"));
    }
    return {};
}

auto PhysicsWorld::step() -> Result<void>
{
    if (auto checked = checkThread(); !checked)
    {
        return std::unexpected(checked.error());
    }
    if (_updating && _callbackCommitted)
    {
        return std::unexpected(invalid("A PhysicsWorld update permits one committed step per tick"));
    }
    auto result = advanceStep();
    if (result && _updating)
    {
        _callbackCommitted = true;
    }
    return result;
}

auto PhysicsWorld::advanceStep() -> Result<void>
{
    if (auto valid = validateStep(*_state); !valid)
    {
        return std::unexpected(valid.error());
    }
    _state->contacts.clear();
    advanceBodies(*_state);
    auto contacts = detectContacts(*_state);
    solveContacts(contacts);
    for (auto& contact : contacts)
    {
        finishContact(contact);
        contact.contact.bodyA = makeBody(contact.bodies.slotA);
        contact.contact.bodyB = makeBody(contact.bodies.slotB);
        _state->contacts.push_back(contact.contact);
    }
    return {};
}

auto PhysicsWorld::getContacts() const -> Result<std::span<const Contact>>
{
    if (auto check = checkThread(); !check)
    {
        return std::unexpected(check.error());
    }
    return std::span<const Contact> {_state->contacts};
}
}
