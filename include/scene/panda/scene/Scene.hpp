#pragma once

/// @file
/// Optional scene identities, transforms and render-view preparation.

#include <cstddef>
#include <cstdint>
#include <glm/ext/matrix_float4x4.hpp>
#include <memory>
#include <optional>
#include <panda/Error.hpp>
#include <panda/StrongAlias.hpp>
#include <panda/math/Transform.hpp>
#include <panda/rendering/Camera.hpp>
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
    rendering::SampleCount requestedSampleCount {rendering::SampleCount::Four};
    /// Linear HDR solid background, used when no skybox is set.
    glm::vec3 backgroundColor {0.025F, 0.035F, 0.05F};
};

/// @brief Initial name and local transform for a scene object.
struct EntityDesc
{
    /// Editable label; names may repeat.
    std::string name {};
    /// Initial local translation, rotation and scale.
    math::Transform localTransform {};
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
struct MeshComponent
{
    /// Standard-format mesh; its originating Engine must outlive this handle.
    resources::Mesh mesh;
    /// Nonnegative finite linear RGBA tint.
    glm::vec4 tint {1.0F};
    /// Material registered in the target Scene. Defaults to the built-in Studio material.
    MaterialId materialId {studioMaterialId};
};

/// @brief Light settings attached to a scene entity; pose follows its world transform.
using Light =
    std::variant<rendering::DirectionalLightSettings, rendering::PointLightSettings, rendering::SpotLightSettings>;

/// @brief A copy of the editable scene state. Editing the copy leaves the Scene untouched.
/// Resource handles retain the original resources. Their owning Engines must outlive the snapshot.
struct SceneSnapshot
{
    /// @brief A live object identified within the captured document.
    struct Object
    {
        /// Stable, document-local ID of this object.
        ObjectId id;
        /// Editable object name; names need not be unique.
        std::string name {};
        /// Transform relative to parentId, or relative to the scene when parentId is empty.
        math::Transform localTransform {};
        /// Stable ID of the parent object, if any.
        std::optional<ObjectId> parentId {};
        /// The object's own visibility flag. Child visibility is independent.
        bool visible {true};
        /// The material ID selects an entry in SceneSnapshot::materials.
        std::optional<MeshComponent> mesh {};
        /// Perspective or orthographic camera attached to this object, if any.
        std::optional<rendering::CameraLens> camera {};
        /// Light attached to this object, if any.
        std::optional<Light> light {};
    };

    /// @brief A registered material and its document-local ID.
    struct RegisteredMaterial
    {
        /// Stable, document-local ID used by mesh components.
        MaterialId id {0};
        /// Material values and resource handles at snapshot time.
        rendering::Material material;
    };

    /// Stable identifier of the captured scene document.
    DocumentId documentId;
    /// Scene-wide render settings captured with the objects.
    SceneSettings settings {};
    /// ID of the active camera object, if one is selected.
    std::optional<ObjectId> activeCameraId {};
    /// Optional preprocessed image-based lighting used by the scene.
    std::optional<rendering::EnvironmentLighting> environment {};
    /// Optional skybox texture used by the scene.
    std::optional<resources::Texture> skybox {};
    /// All registered materials, including the Studio material and unused entries.
    std::vector<RegisteredMaterial> materials {};
    /// Scene objects in snapshot iteration order, with their components and parent links.
    std::vector<Object> objects {};
};

/// @brief Move-only owner of CPU scene objects, transform hierarchy and retained render resource handles.
/// A Scene must outlive any adapter that stores a reference to it.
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
    [[nodiscard]] auto getLocalTransform(const Entity& entity) const -> Result<math::Transform>;

    /// @brief Returns the object's editable label.
    [[nodiscard]] auto getName(const Entity& entity) const -> Result<std::string>;

    /// @brief Replaces the object's editable label; names may repeat.
    [[nodiscard]] auto setName(const Entity& entity, std::string name) -> Result<void>;

    /// @brief Validates and atomically replaces the object's local TRS.
    [[nodiscard]] auto setLocalTransform(const Entity& entity, const math::Transform& transform) -> Result<void>;

    /// @brief Returns the complete cached world matrix, including derived shear.
    [[nodiscard]] auto getWorldMatrix(const Entity& entity) -> Result<glm::mat4>;

    /// @brief Sets world translation, rotation and scale when its local result is representable without shear.
    /// @param entity Object whose world transform is changed.
    /// @param transform World-space translation, rotation and scale.
    [[nodiscard]] auto setWorldTransform(const Entity& entity, const math::Transform& transform) -> Result<void>;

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
    [[nodiscard]] auto setMesh(const Entity& entity, std::optional<MeshComponent> mesh) -> Result<void>;

    /// @brief Creates a scene-owned material and returns its stable document-local ID.
    [[nodiscard]] auto createMaterial(rendering::Material material) -> Result<MaterialId>;

    /// @brief Returns a copy of a registered shared material.
    [[nodiscard]] auto getMaterial(MaterialId materialId) const -> Result<rendering::Material>;

    /// @brief Updates a registered material while preserving its ID and all mesh references to it.
    /// @return InvalidArgument when the ID is unknown.
    [[nodiscard]] auto setMaterial(MaterialId materialId, rendering::Material material) -> Result<void>;

    /// @brief Selects a registered scene material for an object's mesh.
    [[nodiscard]] auto setEntityMaterial(const Entity& entity, MaterialId materialId) -> Result<void>;

    /// @brief Copies an object's current material and assigns the copy to that object's mesh.
    /// @return The new document-local ID, or InvalidArgument when the object has no mesh.
    /// Failure leaves both the object assignment and registered materials unchanged.
    [[nodiscard]] auto cloneAndAssignMaterial(const Entity& entity) -> Result<MaterialId>;

    /// @brief Attaches or removes a validated perspective or orthographic lens.
    /// Setting a lens replaces the previous kind; removing it clears active selection.
    [[nodiscard]] auto setCamera(const Entity& entity, std::optional<rendering::CameraLens> camera) -> Result<void>;

    /// @brief Attaches or removes validated light parameters; point uses world position, directional/spot use world rotation.
    [[nodiscard]] auto setLight(const Entity& entity, std::optional<Light> light) -> Result<void>;

    /// @brief Sets or removes image-based lighting copied into future render snapshots.
    /// Present textures must be sampled RGBA16F cubemaps with one diffuse mip and at least two specular mips.
    [[nodiscard]] auto setEnvironment(std::optional<rendering::EnvironmentLighting> environment) -> Result<void>;

    /// @brief Sets or removes the visible background cubemap copied into future render snapshots.
    /// A present texture must be a sampled RGBA16F cubemap with at least one mip.
    [[nodiscard]] auto setSkybox(std::optional<resources::Texture> skybox) -> Result<void>;

    /// @brief Changes rendering visibility of this object alone; children remain independent.
    [[nodiscard]] auto setVisible(const Entity& entity, bool visible) -> Result<void>;

    /// @brief Selects a live object with a camera lens, or clears the selection when empty.
    /// Deletion/removal of the selected lens also clears the selection.
    [[nodiscard]] auto setActiveCamera(std::optional<Entity> entity) -> Result<void>;

    /// @brief Copies one live object's editable state.
    /// @return Its snapshot or InvalidArgument for a stale or foreign handle.
    [[nodiscard]] auto getObjectSnapshot(const Entity& entity) const -> Result<SceneSnapshot::Object>;

    /// @brief Copies the editable scene state, including hidden objects and inactive cameras.
    /// @return An independent snapshot of the complete document.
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
    [[nodiscard]] auto createRenderView(float aspectRatio) -> Result<rendering::RenderView>;

private:
    friend class detail::SceneDocumentAdapter;
    friend struct ::panda::import::ImportedAsset;
    std::unique_ptr<detail::SceneState> _state;
};
}
