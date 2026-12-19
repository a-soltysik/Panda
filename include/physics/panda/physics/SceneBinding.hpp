#pragma once

/// @file
/// Optional adapter between CPU physics bodies and root Scene entities.

#include <optional>
#include <panda/base/Error.hpp>
#include <panda/physics/PhysicsWorld.hpp>
#include <panda/scene/Scene.hpp>
#include <utility>
#include <vector>

namespace panda::physics
{
/// @brief Synchronizes an explicitly requested PhysicsWorld step to Scene entities.
/// The Scene and PhysicsWorld must outlive this binding and must not move while it exists.
/// Calls use the PhysicsWorld's creating thread.
class SceneBinding final
{
public:
    /// @brief Creates a binding or returns InvalidArgument on the wrong PhysicsWorld thread.
    [[nodiscard]] static auto create(PhysicsWorld& world, panda::scene::Scene& scene) -> Result<SceneBinding>;

    SceneBinding(const SceneBinding&) = delete;
    auto operator=(const SceneBinding&) -> SceneBinding& = delete;
    /// @brief Transfers the adapter and its body associations.
    SceneBinding(SceneBinding&& other) noexcept;
    /// @brief Releases this adapter's association before taking other's.
    auto operator=(SceneBinding&& other) noexcept -> SceneBinding&;
    ~SceneBinding() = default;

    /// @brief Reports whether the binding and its live owners are valid; safe after moving the binding.
    [[nodiscard]] auto isValid() const noexcept -> bool;

    /// @brief Binds a body to a root entity and initializes its pose from that entity.
    [[nodiscard]] auto bind(const Body& body, const panda::scene::Entity& entity) -> Result<void>;
    /// @brief Removes the association without destroying either object.
    [[nodiscard]] auto unbind(const Body& body) -> Result<void>;
    /// @brief Reconfigures an attached static body's pose from its entity.
    [[nodiscard]] auto reconfigureStaticPose(const Body& body) -> Result<void>;
    /// @brief Advances the world once and publishes bound poses after commit.
    [[nodiscard]] auto step() -> Result<void>;

private:
    struct Entry
    {
        Body body;
        panda::scene::Entity entity;
        Pose lastPublishedPose;
    };

    struct PoseUpdate
    {
        Body body;
        BodyState state;
        Pose scenePose;
        Pose lastPublishedPose;
    };

    SceneBinding(PhysicsWorld& world, panda::scene::Scene& scene);
    [[nodiscard]] auto checkWorld() const -> Result<void>;
    [[nodiscard]] auto getEntryPose(const Entry& entry, const BodyState& state) const -> Result<std::optional<Pose>>;
    [[nodiscard]] auto hasBinding(const Body& body, const panda::scene::Entity& entity) const -> bool;
    [[nodiscard]] auto getStaticEntry(const Body& body) -> Result<Entry*>;
    [[nodiscard]] auto collectLivePoses() -> Result<std::vector<PoseUpdate>>;
    [[nodiscard]] auto setKinematicTargets(const std::vector<PoseUpdate>& updates) -> Result<void>;
    [[nodiscard]] auto preparePoses() -> Result<void>;
    [[nodiscard]] auto publishPoses() -> Result<void>;

    PhysicsWorld* _world {};
    panda::scene::Scene* _scene {};
    std::vector<Entry> _entries;
};
}
