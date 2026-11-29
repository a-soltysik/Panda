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

namespace panda::scene
{
namespace detail
{
class SceneState;
class SceneDocumentAdapter;
struct SceneIdentity;
struct MaterialIdTag;
struct AssetIdTag;
struct DocumentIdTag;
}

/// Stable, document-local identifier for one registered scene material.
using MaterialId = StrongAlias<std::uint64_t, detail::MaterialIdTag>;
/// Stable, document-local key assigned by Scene for a referenced render resource.
using AssetId = StrongAlias<std::uint64_t, detail::AssetIdTag>;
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
    /// Material copied into snapshots. Its shader selection applies only to this mesh instance.
    Material material {};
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

/// @brief Handle-free description of one registered scene material.
struct SceneMaterialDocument
{
    MaterialId id {0};                                       ///< Document-local material ID.
    MaterialModel model {MaterialModel::Lit};                ///< Built-in shading model.
    glm::vec4 baseColor {1.0F};                              ///< Linear RGBA base color.
    std::optional<AssetId> baseColorTextureAssetId;          ///< Optional base color texture.
    std::optional<AssetId> metallicRoughnessTextureAssetId;  ///< Optional metallic and roughness texture.
    std::optional<AssetId> emissiveTextureAssetId;           ///< Optional emissive texture.
    std::optional<AssetId> normalTextureAssetId;             ///< Optional normal texture.
    float normalScale {1.0F};                                ///< Multiplier for the tangent-space normal map.
    glm::vec3 emissive {};                                   ///< Linear emissive color.
    float metallic {0.0F};                                   ///< Metallic factor.
    float roughness {1.0F};                                  ///< Perceptual roughness.
    RenderFace renderFace {RenderFace::Front};               ///< Faces selected for rendering.
    AlphaMode alphaMode {AlphaMode::Opaque};                 ///< Alpha coverage or blending mode.
    float alphaCutoff {0.5F};                                ///< Cutoff for masked alpha.
    std::optional<AssetId> occlusionTextureAssetId;          ///< Optional occlusion texture.
    float occlusionStrength {1.0F};                          ///< Strength of the occlusion map.
    std::optional<AssetId> shaderProgramAssetId;             ///< Optional custom graphics program.
};

/// @brief Handle-free mesh component with stable application asset identity.
struct SceneMeshDocument
{
    AssetId assetId {0};                   ///< ID of the mesh resource.
    glm::vec4 tint {1.0F};                 ///< Linear RGBA modulation.
    std::optional<MaterialId> materialId;  ///< Empty keeps the built-in default material values.
};

/// @brief Handle-free environment map references for a scene document.
struct SceneEnvironmentDocument
{
    AssetId diffuseIrradianceAssetId {0};  ///< ID of the diffuse irradiance texture.
    AssetId specularRadianceAssetId {0};   ///< ID of the specular radiance texture.
};

/// @brief One handle-free object record in a scene document.
struct SceneObjectDocument
{
    ObjectId id {0};                        ///< Stable identity within the document.
    std::string name;                       ///< Editable label.
    std::optional<ObjectId> parentId;       ///< Parent ID. An empty value marks a root object.
    Transform localTransform {};            ///< Transform relative to the parent.
    bool visible {true};                    ///< Whether this object contributes visible geometry.
    std::optional<SceneMeshDocument> mesh;  ///< Optional renderable mesh.
    std::optional<std::variant<PerspectiveCamera, OrthographicCamera>>
        camera;                  ///< Optional lens. Pose follows the object transform.
    std::optional<Light> light;  ///< Optional light. Pose follows the object transform.
};

/// @brief Versioned, handle-free value description of the Panda scene state.
struct SceneDocument
{
    std::uint32_t version {1};                            ///< Scene document schema version.
    DocumentId documentId {0};                            ///< Stable identity of the document.
    SceneSettings settings {};                            ///< Renderer and background settings.
    std::optional<ObjectId> activeCameraId;               ///< ID of the object selected as the active camera.
    std::optional<SceneEnvironmentDocument> environment;  ///< Optional environment lighting textures.
    std::optional<AssetId> skyboxAssetId;                 ///< Optional skybox texture.
    std::vector<SceneMaterialDocument> materials;         ///< Registered materials, including Studio.
    std::vector<SceneObjectDocument> objects;             ///< Objects and their components.
};

/// @brief Connects one document asset ID with its runtime resource.
struct SceneAsset
{
    AssetId id {0};                                       ///< Nonzero ID from this scene document.
    std::variant<Mesh, Texture, ShaderProgram> resource;  ///< Valid handle retained by this entry.
};

/// @brief Runtime assets for one document. IDs and resource identities must each be unique.
using SceneAssets = std::vector<SceneAsset>;

/// @brief One scene export with the runtime handles referenced by its document.
struct SceneExport
{
    SceneDocument document;  ///< Handle-free values and asset IDs.
    SceneAssets assets;      ///< Handles to match to their sources when saving a file.
};

/// @brief Move-only owner of CPU scene objects, transform hierarchy and retained render resource handles.
/// CPU scene state is independent of Engine. Any Engine that owns a retained mesh
/// or environment texture must outlive the Scene and snapshots holding that resource.
/// Entities do not retain or dereference a Scene and are resolved only through a live Scene.
/// Calling methods on a moved-from Scene violates the contract and aborts through `expect`.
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

    /// @brief Attaches or removes a retained mesh and tint. Invalid edits leave existing data unchanged.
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

    /// @brief Copies visible draws, active camera and visible lights into renderer input.
    /// @param aspectRatio Finite positive framebuffer width divided by height, supplied each frame.
    /// @return A snapshot retaining its meshes, environment and skybox, or InvalidArgument for a missing camera or invalid pose.
    /// Visible lights retain their optional shadow settings in the returned render snapshot.
    /// Compatible built-in opaque and masked mesh objects share one draw with per-object instances; blended and custom-program objects remain separate.
    /// WindowRenderer::render() and OffscreenRenderer::render() validate renderer input
    /// and the configured light budget.
    /// Camera/light poses require positive uniform world scale without shear.
    /// Calls are serialized with Scene mutation; no GPU work is submitted.
    [[nodiscard]] auto createRenderView(float aspectRatio) -> Result<RenderView>;

    /// @brief Exports scene state as values and stable references. Scene assigns asset IDs automatically.
    [[nodiscard]] auto toDocument() const -> Result<SceneDocument>;

    /// @brief Exports the document with its referenced asset handles in one result.
    [[nodiscard]] auto exportDocument() const -> Result<SceneExport>;

    /// @brief Creates a new Scene after the document validates and all asset references resolve.
    /// @param document Values and references to reconstruct.
    /// @param assets Ready-to-use handles keyed by the document's asset IDs. Empty for a resource-free document.
    [[nodiscard]] static auto fromDocument(const SceneDocument& document, const SceneAssets& assets = {})
        -> Result<Scene>;

private:
    friend class detail::SceneDocumentAdapter;
    std::unique_ptr<detail::SceneState> _state;
};
}
