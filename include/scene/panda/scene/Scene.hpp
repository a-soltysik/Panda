#pragma once

/// @file
/// Optional scene identities, transforms and render-view preparation.

#include <cstddef>
#include <cstdint>
#include <glm/ext/matrix_float4x4.hpp>
#include <memory>
#include <numbers>
#include <optional>
#include <panda/base/Error.hpp>
#include <panda/base/StrongAlias.hpp>
#include <panda/math/Transform.hpp>
#include <panda/rendering/RenderView.hpp>
#include <panda/scene/Entity.hpp>
#include <panda/scene/ObjectId.hpp>
#include <string>
#include <variant>
#include <vector>

namespace panda::import
{
struct ImportedAsset;
}

namespace panda::scene
{
namespace detail
{
class SceneState;
class SceneDocumentAdapter;
struct SceneIdentity;
struct MaterialIdTag;
struct DocumentIdTag;
}

/// Stable, document-local identifier for one registered scene material.
using MaterialId = StrongAlias<std::uint64_t, detail::MaterialIdTag>;
/// Random 64-bit identity for one scene document.
using DocumentId = StrongAlias<std::uint64_t, detail::DocumentIdTag>;
/// ID reserved for the built-in Studio material.
inline constexpr auto studioMaterialId = MaterialId {0};

/// @brief Requested renderer and background values retained by a Scene.
struct SceneSettings
{
    /// Linear RGB multiplier for ambient illumination.
    glm::vec3 ambientColor {1.0F};
    /// Nonnegative ambient intensity; defaults to the renderer's current value.
    float ambientIntensity {0.06F};
    /// Nonnegative multiplier for diffuse and specular environment lighting; defaults to full strength.
    float environmentIntensity {1.0F};
    /// Enables dynamic screen-space occlusion of environment lighting; material occlusion maps are independent.
    bool screenSpaceOcclusionEnabled {true};
    /// Requested MSAA sample count for mesh draws.
    SampleCount requestedSampleCount {SampleCount::Four};
    /// Linear HDR solid background, used when no skybox is set.
    glm::vec3 backgroundColor {0.025F, 0.035F, 0.05F};
};

/// @brief Initial name and local transform for a scene object.
struct EntityDesc
{
    /// Editable label; names may repeat.
    std::string name;
    /// Initial local translation, rotation and scale.
    Transform transform {};
};

/// @brief Selects which transform remains fixed when changing an object's parent.
enum class ReparentMode : std::uint8_t
{
    /// Preserve the object's local transform.
    KeepLocal,
    /// Preserve the object's world matrix when the result is representable as TRS.
    KeepWorld
};

/// @brief Mesh retained by a scene object; uploading remains the application's responsibility.
struct MeshInstance
{
    /// Standard-format mesh; its originating Engine must outlive this handle.
    Mesh mesh;
    /// Nonnegative finite linear RGBA tint.
    glm::vec4 tint {1.0F};
    /// Material registered in the target Scene. Defaults to the built-in Studio material.
    MaterialId materialId {studioMaterialId};
};

/// @brief Perspective lens; pose comes from the object's world transform, looking along local -Z.
struct PerspectiveCamera
{
    /// Vertical field of view in radians.
    float verticalFieldOfViewRadians {1.04719755F};
    /// Positive near distance in meters.
    float nearPlane {0.05F};
    /// Far distance in meters, greater than nearPlane.
    float farPlane {1000.0F};
};

/// @brief Orthographic lens; pose comes from the object's world transform, looking along local -Z.
struct OrthographicCamera
{
    /// Positive vertical span in meters.
    float height {10.0F};
    /// Positive near distance in meters.
    float nearPlane {0.05F};
    /// Far distance in meters, greater than nearPlane.
    float farPlane {1000.0F};
};

/// @brief Directional light shining along the object's local -Z axis.
struct DirectionalLight
{
    /// Nonnegative finite linear RGB color.
    glm::vec3 color {1.0F};
    /// Nonnegative finite intensity multiplier.
    float intensity {3.0F};
    /// Optional dynamic shadow map; empty by default means the light casts no shadow.
    std::optional<ShadowSettings> shadow;
    /// Orthographic shadow width in meters; used only when `shadow` is set.
    float shadowCoverageMeters {30.0F};
};

/// @brief Point light whose position comes from the entity's world transform.
struct PointLight
{
    /// Nonnegative finite linear RGB color.
    glm::vec3 color {1.0F};
    /// Nonnegative finite intensity multiplier.
    float intensity {1.0F};
    /// Positive finite distance in meters where the contribution reaches zero.
    float range {};
    /// Optional dynamic shadow map; empty by default means the light casts no shadow.
    std::optional<ShadowSettings> shadow;
};

/// @brief Spot light whose position and local -Z direction come from the entity's world transform.
struct SpotLight
{
    /// Nonnegative finite linear RGB color.
    glm::vec3 color {1.0F};
    /// Nonnegative finite intensity multiplier.
    float intensity {1.0F};
    /// Positive finite distance in meters where the contribution reaches zero.
    float range {};
    /// Radians from the light axis where angular falloff begins.
    float innerConeAngleRadians {};
    /// Radians from the light axis where angular falloff reaches zero.
    float outerConeAngleRadians {std::numbers::pi_v<float> / 4.0F};
    /// Optional dynamic shadow map; empty by default means the light casts no shadow.
    std::optional<ShadowSettings> shadow;
};

/// @brief One light component attached to a scene entity.
using Light = std::variant<DirectionalLight, PointLight, SpotLight>;

struct SceneSnapshot;

/// @brief Move-only owner of CPU scene objects, transform hierarchy and retained render resource handles.
/// CPU scene state is independent of Engine. Any Engine that owns a retained mesh
/// or environment texture must outlive the Scene and snapshots holding that resource.
/// Entities do not retain or dereference a Scene and are resolved only through a live Scene.
/// Calls must be serialized. Result-returning operations report InvalidArgument
/// for stale or foreign handles; isAlive() returns false. Failed edits leave logical
/// state unchanged; world queries may update derived caches. Mesh uploads remain the application's responsibility.
/// Operations may allocate CPU storage; they do not submit GPU work.
class Scene final
{
public:
    /// @brief Creates an empty Scene.
    Scene();

    Scene(const Scene&) = delete;
    auto operator=(const Scene&) -> Scene& = delete;

    /// @brief Transfers scene identity and objects; existing Entity values remain valid.
    Scene(Scene&& other) noexcept;

    /// @brief Releases previous objects and transfers other's identity; previous handles become stale.
    auto operator=(Scene&& other) noexcept -> Scene&;

    /// @brief Releases scene-owned mesh references and invalidates handles; snapshots retain their meshes.
    ~Scene();

    /// @brief Reports whether this object owns scene state; safe after a move.
    [[nodiscard]] auto isValid() const noexcept -> bool;

    /// @brief Creates an object with no parent and a validated local transform.
    /// @param description Name and initial transform.
    /// @return A scene-scoped handle, or InvalidArgument when the transform is invalid.
    [[nodiscard]] auto createEntity(const EntityDesc& description = {}) -> Result<Entity>;

    /// @brief Creates an object with a supplied ID, for future scene reconstruction.
    /// @return A scene-scoped handle, or InvalidArgument for an invalid transform or duplicate ID.
    [[nodiscard]] auto createEntity(ObjectId objectId, const EntityDesc& description = {}) -> Result<Entity>;

    /// @brief Returns the stable object identifier for a live object.
    [[nodiscard]] auto getObjectId(const Entity& entity) const -> Result<ObjectId>;

    /// @brief Finds a live object by stable object identifier.
    /// @return The current handle, or empty when the identifier is unknown or its object was deleted.
    [[nodiscard]] auto findEntity(ObjectId objectId) const -> std::optional<Entity>;

    /// @brief Returns this document's stable identifier, preserved by save and load.
    [[nodiscard]] auto getDocumentId() const -> DocumentId;

    /// @brief Returns the current renderer settings.
    [[nodiscard]] auto getSettings() const -> SceneSettings;

    /// @brief Validates and replaces renderer settings without changing other scene data.
    [[nodiscard]] auto setSettings(const SceneSettings& settings) -> Result<void>;

    /// @brief Reports whether this Scene currently owns the supplied live handle.
    [[nodiscard]] auto isAlive(const Entity& entity) const noexcept -> bool;

    /// @brief Returns a value snapshot of the object's local TRS.
    [[nodiscard]] auto getLocalTransform(const Entity& entity) const -> Result<Transform>;

    /// @brief Returns the object's editable label.
    [[nodiscard]] auto getName(const Entity& entity) const -> Result<std::string>;

    /// @brief Replaces the object's editable label; names may repeat.
    [[nodiscard]] auto setName(const Entity& entity, std::string name) -> Result<void>;

    /// @brief Validates and atomically replaces the object's local TRS.
    [[nodiscard]] auto setLocalTransform(const Entity& entity, const Transform& transform) -> Result<void>;

    /// @brief Returns the complete cached world matrix, including derived shear.
    [[nodiscard]] auto getWorldTransform(const Entity& entity) -> Result<glm::mat4>;

    /// @brief Sets world space TRS when its local result is representable without shear.
    [[nodiscard]] auto setWorldTransform(const Entity& entity, const Transform& transform) -> Result<void>;

    /// @brief Returns the object's current parent, or an empty optional for a root.
    [[nodiscard]] auto getParent(const Entity& entity) const -> Result<std::optional<Entity>>;

    /// @brief Changes parent while preserving either local or world transform.
    /// @return InvalidArgument for stale/cross-scene handles, cycles, singular parents,
    /// or a keep-world result that requires shear. Failure leaves the hierarchy unchanged.
    [[nodiscard]] auto setParent(const Entity& entity,
                                 const std::optional<Entity>& parent,
                                 ReparentMode mode = ReparentMode::KeepLocal) -> Result<void>;

    /// @brief Deletes an object that has no children.
    [[nodiscard]] auto destroyEntity(const Entity& entity) -> Result<void>;

    /// @brief Deletes an object and all its descendants.
    [[nodiscard]] auto destroySubtree(const Entity& entity) -> Result<void>;

    /// @brief Attaches or removes a retained mesh, tint and registered material assignment.
    /// @return InvalidArgument for an invalid mesh or tint or a material ID absent from this Scene.
    /// Failed edits leave the existing component unchanged.
    [[nodiscard]] auto setMesh(const Entity& entity, std::optional<MeshInstance> mesh) -> Result<void>;

    /// @brief Registers a scene-owned material and returns its stable document-local ID.
    [[nodiscard]] auto registerMaterial(Material material) -> Result<MaterialId>;

    /// @brief Returns a copy of a registered shared material.
    [[nodiscard]] auto getRegisteredMaterial(MaterialId materialId) const -> Result<Material>;

    /// @brief Updates a registered material while preserving its ID and all mesh references to it.
    /// @return InvalidArgument when the ID is unknown.
    [[nodiscard]] auto setRegisteredMaterial(MaterialId materialId, Material material) -> Result<void>;

    /// @brief Selects a registered scene material for an object's mesh.
    [[nodiscard]] auto setSceneMaterial(const Entity& entity, MaterialId materialId) -> Result<void>;

    /// @brief Copies an object's current material and assigns the copy to that object's mesh.
    /// @return The new document-local ID, or InvalidArgument when the object has no mesh.
    /// Failure leaves both the object assignment and registered materials unchanged.
    [[nodiscard]] auto cloneMaterialForEntity(const Entity& entity) -> Result<MaterialId>;

    /// @brief Attaches or removes a validated perspective lens; removing it clears active selection.
    [[nodiscard]] auto setCamera(const Entity& entity, std::optional<PerspectiveCamera> camera) -> Result<void>;

    /// @brief Attaches or removes a validated orthographic lens; setting either lens replaces the other kind.
    [[nodiscard]] auto setOrthographicCamera(const Entity& entity, std::optional<OrthographicCamera> camera)
        -> Result<void>;

    /// @brief Attaches or removes validated light parameters; point uses world position, directional/spot use world rotation.
    [[nodiscard]] auto setLight(const Entity& entity, std::optional<Light> light) -> Result<void>;

    /// @brief Sets or removes image-based lighting copied into future render snapshots.
    void setEnvironment(std::optional<EnvironmentLighting> environment);

    /// @brief Sets or removes the visible background cubemap copied into future render snapshots.
    void setSkybox(std::optional<Texture> skybox);

    /// @brief Changes rendering visibility of this object alone; children remain independent.
    [[nodiscard]] auto setVisible(const Entity& entity, bool visible) -> Result<void>;

    /// @brief Selects a live object with a camera lens. Deletion/removal clears the selection.
    [[nodiscard]] auto setActiveCamera(const Entity& entity) -> Result<void>;

    /// @brief Copies the editable scene state, including hidden objects and inactive cameras.
    /// @return An independent snapshot. Include <panda/scene/SceneSnapshot.hpp> to use it.
    /// Calls are serialized with Scene mutation; no GPU work is submitted.
    [[nodiscard]] auto getSnapshot() const -> SceneSnapshot;

    /// @brief Copies visible draws, active camera and visible lights into renderer input.
    /// @param aspectRatio Finite positive framebuffer width divided by height, supplied each frame.
    /// @return A snapshot retaining its meshes, environment and skybox, or InvalidArgument for a missing camera or invalid pose.
    /// Visible lights retain their optional shadow settings in the returned render snapshot.
    /// Compatible built-in opaque and masked mesh objects share one draw with per-object instances; blended and custom-program objects remain separate.
    /// RenderFrame::render() validates renderer input and the configured light budget.
    /// Camera/light poses require positive uniform world scale without shear.
    /// Calls are serialized with Scene mutation; no GPU work is submitted.
    [[nodiscard]] auto createRenderView(float aspectRatio) -> Result<RenderView>;

private:
    friend class detail::SceneDocumentAdapter;
    friend struct ::panda::import::ImportedAsset;
    std::unique_ptr<detail::SceneState> _state;
};
}
