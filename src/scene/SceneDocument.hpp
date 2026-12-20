#pragma once

#include <cstdint>
#include <glm/ext/vector_float3.hpp>
#include <glm/ext/vector_float4.hpp>
#include <optional>
#include <panda/StrongAlias.hpp>
#include <panda/math/Transform.hpp>
#include <panda/rendering/GraphicsProgram.hpp>
#include <panda/resources/Mesh.hpp>
#include <panda/resources/Texture.hpp>
#include <panda/scene/Scene.hpp>
#include <string>
#include <variant>
#include <vector>

namespace panda::scene::detail
{
using SceneResource =
    std::variant<panda::resources::Mesh, panda::resources::Texture, panda::rendering::GraphicsProgram>;

struct AssetIdTag;
using AssetId = StrongAlias<std::uint64_t, AssetIdTag>;

/// @brief Handle-free description of one registered scene material.
struct SceneMaterialDocument
{
    MaterialId id {0};                                                             ///< Document-local material ID.
    panda::rendering::MaterialModel model {panda::rendering::MaterialModel::Lit};  ///< Built-in shading model.
    glm::vec4 baseColor {1.0F};                                                    ///< Linear RGBA base color.
    std::optional<AssetId> baseColorTextureAssetId;                                ///< Optional base color texture.
    std::optional<AssetId> metallicRoughnessTextureAssetId;  ///< Optional metallic and roughness texture.
    std::optional<AssetId> emissiveTextureAssetId;           ///< Optional emissive texture.
    std::optional<AssetId> normalTextureAssetId;             ///< Optional normal texture.
    float normalScale {1.0F};                                ///< Multiplier for the tangent-space normal map.
    glm::vec3 emissive {};                                   ///< Linear emissive color.
    float metallic {0.0F};                                   ///< Metallic factor.
    float roughness {1.0F};                                  ///< Perceptual roughness.
    panda::rendering::RenderFace renderFace {panda::rendering::RenderFace::Front};  ///< Faces selected for rendering.
    panda::rendering::AlphaMode alphaMode {panda::rendering::AlphaMode::Opaque};  ///< Alpha coverage or blending mode.
    float alphaCutoff {0.5F};                                                     ///< Cutoff for masked alpha.
    std::optional<AssetId> occlusionTextureAssetId;                               ///< Optional occlusion texture.
    float occlusionStrength {1.0F};                                               ///< Strength of the occlusion map.
    std::optional<AssetId> shaderProgramAssetId;                                  ///< Optional custom graphics program.
};

/// @brief Handle-free mesh component with stable application asset identity.
struct SceneMeshDocument
{
    AssetId assetId {0};                   ///< ID of the mesh resource.
    glm::vec4 tint {1.0F};                 ///< Linear RGBA modulation.
    std::optional<MaterialId> materialId;  ///< Empty in older files means the original default values.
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
    ObjectId id {0};                                     ///< Stable identity within the document.
    std::string name;                                    ///< Editable label.
    std::optional<ObjectId> parentId;                    ///< Parent ID. An empty value marks a root object.
    panda::math::Transform localTransform {};            ///< Transform relative to the parent.
    bool visible {true};                                 ///< Whether this object contributes visible geometry.
    std::optional<SceneMeshDocument> mesh;               ///< Optional renderable mesh.
    std::optional<panda::rendering::CameraLens> camera;  ///< Optional lens. Pose follows the object transform.
    std::optional<panda::scene::Light> light;            ///< Optional light. Pose follows the object transform.
};

/// @brief Versioned, handle-free value description of the Panda scene state.
struct SceneDocument
{
    std::uint32_t version {2};                            ///< Scene document schema version.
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
    AssetId id {0};          ///< Nonzero ID from this scene document.
    SceneResource resource;  ///< Valid handle retained by this entry.
};

/// @brief Runtime assets for one document. IDs and resource identities must each be unique.
using SceneAssets = std::vector<SceneAsset>;

/// @brief One scene export with the runtime handles referenced by its document.
struct SceneExport
{
    SceneDocument document;  ///< Handle-free values and asset IDs.
    SceneAssets assets;      ///< Handles to match to their sources when saving a file.
};

}
