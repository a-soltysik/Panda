#include <algorithm>
#include <cmath>
#include <expected>
#include <glm/ext/quaternion_geometric.hpp>
#include <glm/geometric.hpp>
#include <optional>
#include <panda/base/Error.hpp>
#include <panda/diagnostics/Assert.hpp>
#include <panda/diagnostics/Logger.hpp>
#include <panda/physics/PhysicsWorld.hpp>
#include <panda/physics/SceneBinding.hpp>
#include <panda/scene/Entity.hpp>
#include <panda/scene/Scene.hpp>
#include <string>
#include <utility>
#include <vector>

namespace panda::physics
{
namespace
{
auto invalid(std::string message) -> Error
{
    return makeError(ErrorCode::InvalidArgument, std::move(message));
}

auto samePose(const Pose& firstPose, const Pose& secondPose) -> bool;

auto getEntityPose(const panda::scene::Scene& scene, const panda::scene::Entity& entity) -> Result<Pose>
{
    const auto parent = scene.getParent(entity);
    if (!parent)
    {
        return std::unexpected(parent.error());
    }
    if (parent->has_value())
    {
        return std::unexpected(invalid("Physics-bound Scene entities must be hierarchy roots"));
    }
    const auto transform = expect(scene.getLocalTransform(entity), "Live Scene entity has no local transform");
    static constexpr auto scaleTolerance = 1.0e-5F;
    if (std::abs(transform.scale.x - 1.0F) > scaleTolerance || std::abs(transform.scale.y - 1.0F) > scaleTolerance ||
        std::abs(transform.scale.z - 1.0F) > scaleTolerance)
    {
        return std::unexpected(invalid("Physics-bound Scene entities must have identity scale"));
    }
    return Pose {.position = transform.position, .rotation = glm::normalize(transform.rotation)};
}

auto samePose(const Pose& firstPose, const Pose& secondPose) -> bool
{
    const auto positionDelta = firstPose.position - secondPose.position;
    return glm::dot(positionDelta, positionDelta) <= 1.0e-8F &&
           std::abs(glm::dot(firstPose.rotation, secondPose.rotation)) >= 0.99999F;
}

auto writeEntityPose(panda::scene::Scene& scene, const panda::scene::Entity& entity, const Pose& pose) -> Result<void>
{
    auto transform = scene.getLocalTransform(entity);
    if (!transform)
    {
        return std::unexpected(transform.error());
    }
    transform->position = pose.position;
    transform->rotation = pose.rotation;
    return scene.setWorldTransform(entity, *transform);
}

auto getBindingStateAndPose(const PhysicsWorld& world,
                            const panda::scene::Scene& scene,
                            const Body& body,
                            const panda::scene::Entity& entity) -> Result<std::pair<BodyState, Pose>>
{
    const auto bodyState = world.getBodyState(body);
    if (!bodyState)
    {
        return std::unexpected(bodyState.error());
    }
    auto pose = getEntityPose(scene, entity);
    if (!pose)
    {
        return std::unexpected(pose.error());
    }
    return std::pair {*bodyState, *pose};
}

auto setInitialBodyPose(PhysicsWorld& world, const Body& body, BodyType type, const Pose& pose) -> Result<void>
{
    if (type == BodyType::Static)
    {
        return world.setStaticPose(body, pose);
    }
    return world.teleport(body, pose, TeleportVelocity::Keep);
}
}

SceneBinding::SceneBinding(PhysicsWorld& world, panda::scene::Scene& scene)
    : _world {&world},
      _scene {&scene}
{
}

auto SceneBinding::create(PhysicsWorld& world, panda::scene::Scene& scene) -> Result<SceneBinding>
{
    expect(world.isValid(), "Cannot bind a moved-from PhysicsWorld");
    expect(scene.isValid(), "Cannot bind a moved-from Scene");
    const auto fixedTimeStep = world.getFixedTimeStep();
    if (!fixedTimeStep)
    {
        return std::unexpected(fixedTimeStep.error());
    }
    return SceneBinding {world, scene};
}

SceneBinding::SceneBinding(SceneBinding&& other) noexcept
    : _world {std::exchange(other._world, nullptr)},
      _scene {std::exchange(other._scene, nullptr)},
      _entries {std::move(other._entries)}
{
}

auto SceneBinding::operator=(SceneBinding&& other) noexcept -> SceneBinding&
{
    if (this != &other)
    {
        _world = std::exchange(other._world, nullptr);
        _scene = std::exchange(other._scene, nullptr);
        _entries = std::move(other._entries);
    }
    return *this;
}

auto SceneBinding::isValid() const noexcept -> bool
{
    return _world != nullptr && _scene != nullptr && _world->isValid() && _scene->isValid();
}

auto SceneBinding::checkWorld() const -> Result<void>
{
    if (_world == nullptr || _scene == nullptr)
    {
        expect(false, "Cannot use a moved-from SceneBinding");
        std::unreachable();
    }
    expect(_world->isValid(), "SceneBinding refers to a moved-from PhysicsWorld");
    expect(_scene->isValid(), "SceneBinding refers to a moved-from Scene");
    const auto fixedTimeStep = _world->getFixedTimeStep();
    if (!fixedTimeStep)
    {
        return std::unexpected(fixedTimeStep.error());
    }
    return {};
}

auto SceneBinding::collectLivePoses() -> Result<std::vector<PoseUpdate>>
{
    auto updates = std::vector<PoseUpdate> {};
    for (auto entry = _entries.begin(); entry != _entries.end();)
    {
        const auto bodyState = _world->getBodyState(entry->body);
        if (!bodyState)
        {
            entry = _entries.erase(entry);
            continue;
        }
        auto pose = getEntryPose(*entry, *bodyState);
        if (!pose)
        {
            return std::unexpected(pose.error());
        }
        if (!pose->has_value())
        {
            entry = _entries.erase(entry);
            continue;
        }
        updates.push_back({.body = entry->body,
                           .state = *bodyState,
                           .scenePose = **pose,
                           .lastPublishedPose = entry->lastPublishedPose});
        ++entry;
    }
    return updates;
}

auto SceneBinding::getEntryPose(const Entry& entry, const BodyState& state) const -> Result<std::optional<Pose>>
{
    if (!_scene->isAlive(entry.entity))
    {
        panda::log::Logger::instance().write(panda::log::Level::Warning,
                                             "PhysicsWorld detached a body after its Scene entity was deleted");
        return std::optional<Pose> {};
    }
    auto pose = getEntityPose(*_scene, entry.entity);
    if (!pose)
    {
        return std::unexpected(pose.error());
    }
    if (state.type == BodyType::Static && !samePose(state.pose, *pose))
    {
        return std::unexpected(invalid("Static Scene collider changed; call reconfigureStaticPose()"));
    }
    if (state.type == BodyType::Dynamic && !samePose(entry.lastPublishedPose, *pose) && !samePose(state.pose, *pose))
    {
        return std::unexpected(invalid("Dynamic Scene pose changed; use PhysicsWorld::teleport()"));
    }
    return std::optional<Pose> {*pose};
}

auto SceneBinding::hasBinding(const Body& body, const panda::scene::Entity& entity) const -> bool
{
    return std::ranges::any_of(_entries, [&](const auto& entry) {
        return entry.body == body || entry.entity == entity;
    });
}

auto SceneBinding::setKinematicTargets(const std::vector<PoseUpdate>& updates) -> Result<void>
{
    for (const auto& update : updates)
    {
        if (update.state.type != BodyType::Kinematic || !samePose(update.state.pose, update.lastPublishedPose))
        {
            continue;
        }
        if (auto result = _world->setKinematicTarget(update.body, update.scenePose); !result)
        {
            return std::unexpected(result.error());
        }
    }
    return {};
}

auto SceneBinding::publishPoses() -> Result<void>
{
    for (auto& entry : _entries)
    {
        const auto state = _world->getBodyState(entry.body);
        if (!state)
        {
            return std::unexpected(state.error());
        }
        if (state->type == BodyType::Static)
        {
            continue;
        }
        if (auto published = writeEntityPose(*_scene, entry.entity, state->pose); !published)
        {
            return std::unexpected(published.error());
        }
        entry.lastPublishedPose = state->pose;
    }
    return {};
}

auto SceneBinding::bind(const Body& body, const panda::scene::Entity& entity) -> Result<void>
{
    if (auto checked = checkWorld(); !checked)
    {
        return checked;
    }
    const auto initial = getBindingStateAndPose(*_world, *_scene, body, entity);
    if (!initial)
    {
        return std::unexpected(initial.error());
    }
    if (hasBinding(body, entity))
    {
        return std::unexpected(invalid("A SceneBinding cannot bind a body or entity more than once"));
    }
    if (auto initialized = setInitialBodyPose(*_world, body, initial->first.type, initial->second); !initialized)
    {
        return std::unexpected(initialized.error());
    }
    _entries.push_back({.body = body, .entity = entity, .lastPublishedPose = initial->second});
    return {};
}

auto SceneBinding::unbind(const Body& body) -> Result<void>
{
    if (auto checked = checkWorld(); !checked)
    {
        return checked;
    }
    const auto entry = std::ranges::find(_entries, body, &Entry::body);
    if (entry == _entries.end())
    {
        return std::unexpected(invalid("Body is not bound to this Scene"));
    }
    _entries.erase(entry);
    return {};
}

auto SceneBinding::getStaticEntry(const Body& body) -> Result<Entry*>
{
    auto entry = std::ranges::find(_entries, body, &Entry::body);
    if (entry == _entries.end())
    {
        return std::unexpected(invalid("Body is not bound to this Scene"));
    }
    const auto state = _world->getBodyState(body);
    if (!state)
    {
        return std::unexpected(state.error());
    }
    if (state->type != BodyType::Static)
    {
        return std::unexpected(invalid("Only static bodies accept explicit Scene pose reconfiguration"));
    }
    return &*entry;
}

auto SceneBinding::reconfigureStaticPose(const Body& body) -> Result<void>
{
    if (auto checked = checkWorld(); !checked)
    {
        return checked;
    }
    auto entry = getStaticEntry(body);
    if (!entry)
    {
        return std::unexpected(entry.error());
    }
    const auto pose = getEntityPose(*_scene, (*entry)->entity);
    if (!pose)
    {
        return std::unexpected(pose.error());
    }
    if (auto configured = _world->setStaticPose(body, *pose); !configured)
    {
        return std::unexpected(configured.error());
    }
    (*entry)->lastPublishedPose = *pose;
    return {};
}

auto SceneBinding::step() -> Result<void>
{
    if (auto checked = checkWorld(); !checked)
    {
        return checked;
    }
    auto updates = collectLivePoses();
    if (!updates)
    {
        return std::unexpected(updates.error());
    }
    if (auto targets = setKinematicTargets(*updates); !targets)
    {
        return std::unexpected(targets.error());
    }
    if (auto result = _world->step(); !result)
    {
        return std::unexpected(result.error());
    }
    return publishPoses();
}
}
