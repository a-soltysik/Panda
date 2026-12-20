#include "SceneDocumentAdapter.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <glm/ext/vector_float3.hpp>
#include <glm/ext/vector_float4.hpp>
#include <limits>
#include <map>
#include <memory>
#include <optional>
#include <panda/Error.hpp>
#include <panda/diagnostics/Assert.hpp>
#include <panda/rendering/GraphicsProgram.hpp>
#include <panda/rendering/RenderView.hpp>
#include <panda/rendering/SampleCount.hpp>
#include <panda/rendering/ShaderResources.hpp>
#include <panda/resources/Mesh.hpp>
#include <panda/resources/Texture.hpp>
#include <panda/scene/Entity.hpp>
#include <panda/scene/ObjectId.hpp>
#include <panda/scene/Scene.hpp>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include "SceneDocument.hpp"
#include "SceneState.hpp"

namespace panda::scene::detail
{
auto SceneAssetRegistry::remember(const SceneAsset& asset) -> bool
{
    const auto resourceId = std::visit(
        [](const auto& resource) {
            return resource.getId();
        },
        asset.resource);
    const auto id = asset.id.getValue();
    if (id == 0 || resourceId == 0 || !_ids.emplace(resourceId, asset.id).second)
    {
        return false;
    }
    if (_nextId != 0 && id >= _nextId)
    {
        _nextId = id + 1;
    }
    return true;
}

auto SceneAssetRegistry::identify(std::uint64_t resourceId) -> Result<AssetId>
{
    if (const auto found = _ids.find(resourceId); found != _ids.end())
    {
        return found->second;
    }
    if (_nextId == 0 || resourceId == 0)
    {
        return std::unexpected {makeError(ErrorCode::NotSerializable, "Invalid resource or asset IDs exhausted")};
    }
    const auto id = AssetId {_nextId++};
    _ids.emplace(resourceId, id);
    return id;
}

class AssetExport final
{
public:
    explicit AssetExport(SceneAssetRegistry& ids)
        : _ids {ids}
    {
    }

    template <typename Resource>
    auto identify(const Resource& resource, std::string_view path) -> Result<AssetId>
    {
        auto id = _ids.identify(resource.getId());
        if (!id)
        {
            return std::unexpected {makeError(ErrorCode::NotSerializable,
                                              std::string {path} + ": invalid resource or asset IDs exhausted")};
        }
        if (_exported.insert(id->getValue()).second)
        {
            _assets.push_back({*id, resource});
        }
        return id;
    }

    [[nodiscard]] auto release() -> SceneAssets
    {
        return std::move(_assets);
    }

private:
    SceneAssets _assets;
    SceneAssetRegistry& _ids;
    std::set<std::uint64_t> _exported;
};

namespace
{
template <typename Resource>
auto getAsset(const AssetLookup& assets, AssetId id, std::string_view path) -> Result<Resource>
{
    const auto found = assets.find(id.getValue());
    if (found != assets.end())
    {
        if (const auto* resource = std::get_if<Resource>(&found->second->resource))
        {
            return *resource;
        }
    }
    return std::unexpected {makeError(
        ErrorCode::InvalidArgument,
        std::string {path} + ": missing asset or wrong resource type for ID " + std::to_string(id.getValue()))};
}

auto contextualize(Error error, std::string_view path) -> Error
{
    error.message = std::string {path} + ": " + error.message;
    return error;
}

auto invalidAt(std::string_view path, std::string_view message) -> Error
{
    return makeError(ErrorCode::InvalidArgument, std::string {path} + ": " + std::string {message});
}

auto notSerializable(std::string_view path, std::string_view message) -> Error
{
    return makeError(ErrorCode::NotSerializable, std::string {path} + ": " + std::string {message});
}

auto isFiniteColor(glm::vec3 value) -> bool
{
    return std::isfinite(value.x) && std::isfinite(value.y) && std::isfinite(value.z);
}

auto isFiniteColor(glm::vec4 value) -> bool
{
    return isFiniteColor(glm::vec3 {value}) && std::isfinite(value.w);
}

auto isNonnegative(glm::vec3 value) -> bool
{
    return value.x >= 0.0F && value.y >= 0.0F && value.z >= 0.0F;
}

auto isNonnegative(glm::vec4 value) -> bool
{
    return isNonnegative(glm::vec3 {value}) && value.w >= 0.0F;
}

auto isValidSettings(const SceneSettings& settings) -> bool
{
    return isFiniteColor(settings.ambientColor) && isNonnegative(settings.ambientColor) &&
           std::isfinite(settings.ambientIntensity) && settings.ambientIntensity >= 0.0F &&
           std::isfinite(settings.environmentIntensity) && settings.environmentIntensity >= 0.0F &&
           isFiniteColor(settings.backgroundColor) && isNonnegative(settings.backgroundColor) &&
           (settings.requestedSampleCount == panda::rendering::SampleCount::One ||
            settings.requestedSampleCount == panda::rendering::SampleCount::Two ||
            settings.requestedSampleCount == panda::rendering::SampleCount::Four);
}

auto isValidMaterialValues(const SceneMaterialDocument& material) -> bool
{
    return (material.model == panda::rendering::MaterialModel::Lit ||
            material.model == panda::rendering::MaterialModel::Unlit) &&
           isFiniteColor(material.baseColor) && isNonnegative(material.baseColor) && isFiniteColor(material.emissive) &&
           isNonnegative(material.emissive) && std::isfinite(material.normalScale) &&
           std::isfinite(material.metallic) && std::isfinite(material.roughness) &&
           std::isfinite(material.alphaCutoff) && material.alphaCutoff >= 0.0F && material.alphaCutoff <= 1.0F &&
           std::isfinite(material.occlusionStrength) &&
           (material.renderFace == panda::rendering::RenderFace::Front ||
            material.renderFace == panda::rendering::RenderFace::Back ||
            material.renderFace == panda::rendering::RenderFace::Both) &&
           (material.alphaMode == panda::rendering::AlphaMode::Opaque ||
            material.alphaMode == panda::rendering::AlphaMode::Mask ||
            material.alphaMode == panda::rendering::AlphaMode::Blend);
}

struct MaterialTextureField
{
    panda::resources::Texture panda::rendering::Material::* resource;
    std::optional<AssetId> SceneMaterialDocument::* asset;
    std::string_view name;
};

constexpr auto materialTextureFields = std::array {
    MaterialTextureField {.resource = &panda::rendering::Material::baseColorTexture,
                          .asset = &SceneMaterialDocument::baseColorTextureAssetId,
                          .name = ".baseColorTexture"        },
    MaterialTextureField {.resource = &panda::rendering::Material::metallicRoughnessTexture,
                          .asset = &SceneMaterialDocument::metallicRoughnessTextureAssetId,
                          .name = ".metallicRoughnessTexture"},
    MaterialTextureField {.resource = &panda::rendering::Material::emissiveTexture,
                          .asset = &SceneMaterialDocument::emissiveTextureAssetId,
                          .name = ".emissiveTexture"         },
    MaterialTextureField {.resource = &panda::rendering::Material::normalTexture,
                          .asset = &SceneMaterialDocument::normalTextureAssetId,
                          .name = ".normalTexture"           },
    MaterialTextureField {.resource = &panda::rendering::Material::occlusionTexture,
                          .asset = &SceneMaterialDocument::occlusionTextureAssetId,
                          .name = ".occlusionTexture"        },
};

template <typename Resource>
auto optionalAssetId(const Resource& resource, AssetExport& assets, std::string_view path)
    -> Result<std::optional<AssetId>>
{
    if (!resource.isValid())
    {
        return std::optional<AssetId> {};
    }
    return assets.identify(resource, path).transform([](AssetId id) {
        return std::optional<AssetId> {id};
    });
}

template <typename Resource>
auto optionalResource(const std::optional<AssetId>& id, const AssetLookup& lookup, std::string_view path)
    -> Result<Resource>
{
    return id ? getAsset<Resource>(lookup, *id, path) : Result<Resource> {Resource {}};
}

auto exportMaterialAssets(const panda::rendering::Material& material,
                          SceneMaterialDocument& document,
                          AssetExport& assets,
                          std::string_view path) -> Result<void>
{
    if (!material.shaderResources.getBindings().empty())
    {
        return std::unexpected {
            notSerializable(path, "application shader resources belong to the application document")};
    }
    for (const auto& field : materialTextureFields)
    {
        auto id = optionalAssetId(material.*field.resource, assets, std::string {path} + std::string {field.name});
        if (!id)
        {
            return std::unexpected {id.error()};
        }
        document.*field.asset = *id;
    }
    auto program = optionalAssetId(material.shaderProgram, assets, std::string {path} + ".shaderProgram");
    if (!program)
    {
        return std::unexpected {program.error()};
    }
    document.shaderProgramAssetId = *program;
    return {};
}

auto materialToDocument(MaterialId id,
                        const panda::rendering::Material& material,
                        AssetExport& assets,
                        std::string_view path) -> Result<SceneMaterialDocument>
{
    auto result = SceneMaterialDocument {.id = id,
                                         .model = material.model,
                                         .baseColor = material.baseColor,
                                         .baseColorTextureAssetId = std::nullopt,
                                         .metallicRoughnessTextureAssetId = std::nullopt,
                                         .emissiveTextureAssetId = std::nullopt,
                                         .normalTextureAssetId = std::nullopt,
                                         .normalScale = material.normalScale,
                                         .emissive = material.emissive,
                                         .metallic = material.metallic,
                                         .roughness = material.roughness,
                                         .renderFace = material.renderFace,
                                         .alphaMode = material.alphaMode,
                                         .alphaCutoff = material.alphaCutoff,
                                         .occlusionTextureAssetId = std::nullopt,
                                         .occlusionStrength = material.occlusionStrength,
                                         .shaderProgramAssetId = std::nullopt};
    if (!isValidMaterialValues(result))
    {
        return std::unexpected {notSerializable(path, "material values are invalid")};
    }
    const auto exported = exportMaterialAssets(material, result, assets, path);
    if (!exported)
    {
        return std::unexpected {exported.error()};
    }
    return result;
}

auto restoreMaterialAssets(const SceneMaterialDocument& source,
                           panda::rendering::Material& material,
                           const AssetLookup& lookup,
                           std::string_view path) -> Result<void>
{
    for (const auto& field : materialTextureFields)
    {
        auto texture = optionalResource<panda::resources::Texture>(source.*field.asset,
                                                                   lookup,
                                                                   std::string {path} + std::string {field.name});
        if (!texture)
        {
            return std::unexpected {texture.error()};
        }
        material.*field.resource = std::move(*texture);
    }
    auto program = optionalResource<panda::rendering::GraphicsProgram>(source.shaderProgramAssetId,
                                                                       lookup,
                                                                       std::string {path} + ".shaderProgram");
    if (!program)
    {
        return std::unexpected {program.error()};
    }
    material.shaderProgram = std::move(*program);
    return {};
}

auto materialFromDocument(const SceneMaterialDocument& source, const AssetLookup& lookup, std::string_view path)
    -> Result<panda::rendering::Material>
{
    auto material = panda::rendering::Material {.model = source.model,
                                                .baseColor = source.baseColor,
                                                .baseColorTexture = {},
                                                .metallicRoughnessTexture = {},
                                                .emissiveTexture = {},
                                                .normalTexture = {},
                                                .normalScale = source.normalScale,
                                                .emissive = source.emissive,
                                                .metallic = source.metallic,
                                                .roughness = source.roughness,
                                                .renderFace = source.renderFace,
                                                .alphaMode = source.alphaMode,
                                                .alphaCutoff = source.alphaCutoff,
                                                .occlusionTexture = {},
                                                .occlusionStrength = source.occlusionStrength,
                                                .shaderProgram = {},
                                                .shaderResources = {}};
    const auto restored = restoreMaterialAssets(source, material, lookup, path);
    if (!restored)
    {
        return std::unexpected {restored.error()};
    }
    return material;
}

auto isDefaultMaterial(const panda::rendering::Material& material) -> bool
{
    const auto defaults = panda::rendering::Material {};
    return material.model == defaults.model && material.baseColor == defaults.baseColor &&
           !material.baseColorTexture.isValid() && !material.metallicRoughnessTexture.isValid() &&
           !material.emissiveTexture.isValid() && !material.normalTexture.isValid() &&
           material.normalScale == defaults.normalScale && material.emissive == defaults.emissive &&
           material.metallic == defaults.metallic && material.roughness == defaults.roughness &&
           material.renderFace == defaults.renderFace && material.alphaMode == defaults.alphaMode &&
           material.alphaCutoff == defaults.alphaCutoff && !material.occlusionTexture.isValid() &&
           material.occlusionStrength == defaults.occlusionStrength && !material.shaderProgram.isValid() &&
           material.shaderResources.getBindings().empty();
}

using ParentMap = std::map<ObjectId, std::optional<ObjectId>>;
enum class Visit : std::uint8_t
{
    Unseen,
    Active,
    Done
};

auto visitParents(ObjectId start, const ParentMap& parents, std::map<ObjectId, Visit>& visits) -> Result<void>
{
    auto chain = std::vector<ObjectId> {};
    auto current = std::optional<ObjectId> {start};
    while (current && visits[*current] == Visit::Unseen)
    {
        const auto entry = parents.find(*current);
        if (entry == parents.end())
        {
            return std::unexpected {invalidAt("objects", "parentId refers to an unknown ObjectId")};
        }
        visits[*current] = Visit::Active;
        chain.push_back(*current);
        current = entry->second;
    }
    if (current && visits[*current] == Visit::Active)
    {
        return std::unexpected {invalidAt("objects", "parentId references contain a cycle")};
    }
    for (const auto id : chain)
    {
        visits[id] = Visit::Done;
    }
    return {};
}

auto validateHierarchy(const ParentMap& parents) -> Result<void>
{
    auto visits = std::map<ObjectId, Visit> {};
    for (const auto& entry : parents)
    {
        if (auto visited = visitParents(entry.first, parents, visits); !visited)
        {
            return visited;
        }
    }
    return {};
}

using MaterialKeys = std::set<std::uint64_t>;

auto validateMaterials(const std::vector<SceneMaterialDocument>& materials) -> Result<MaterialKeys>
{
    auto ids = MaterialKeys {};
    for (const auto& material : materials)
    {
        const auto path = "materials[" + std::to_string(material.id.getValue()) + "]";
        if (!ids.insert(material.id.getValue()).second)
        {
            return std::unexpected {invalidAt(path, "duplicate material ID")};
        }
        if (!isValidMaterialValues(material))
        {
            return std::unexpected {invalidAt(path, "material fields are invalid")};
        }
    }
    if (!ids.contains(studioMaterialId.getValue()))
    {
        return std::unexpected {invalidAt("materials", "Studio material record is missing")};
    }
    return ids;
}

auto validateMesh(const std::optional<SceneMeshDocument>& mesh, const MaterialKeys& materials, const std::string& path)
    -> Result<void>
{
    if (!mesh)
    {
        return {};
    }
    if (!isFiniteColor(mesh->tint))
    {
        return std::unexpected {invalidAt(path + ".mesh.tint", "tint must be finite")};
    }
    if (mesh->materialId && !materials.contains(mesh->materialId->getValue()))
    {
        return std::unexpected {invalidAt(path + ".mesh.materialId", "scene material ID is unknown")};
    }
    return {};
}

auto validateObjects(const SceneDocument& document, const MaterialKeys& materials) -> Result<void>
{
    auto parents = ParentMap {};
    auto hasActiveCamera = !document.activeCameraId.has_value();
    for (const auto& object : document.objects)
    {
        const auto path = "objects[" + std::to_string(object.id.getValue()) + "]";
        if (!parents.emplace(object.id, object.parentId).second)
        {
            return std::unexpected {invalidAt(path + ".id", "duplicate ObjectId")};
        }
        if (auto valid = validateMesh(object.mesh, materials, path); !valid)
        {
            return valid;
        }
        hasActiveCamera = hasActiveCamera || (object.id == document.activeCameraId && object.camera.has_value());
    }
    if (!hasActiveCamera)
    {
        return std::unexpected {invalidAt("activeCameraId", "ID does not identify an object with a camera")};
    }
    return validateHierarchy(parents);
}

auto validateDocument(const SceneDocument& document) -> Result<void>
{
    if (document.version != 1 && document.version != 2)
    {
        return std::unexpected {invalidAt("version", "unsupported SceneDocument version")};
    }
    if (!isValidSettings(document.settings))
    {
        return std::unexpected {invalidAt("settings", "renderer settings are invalid")};
    }
    return validateMaterials(document.materials).and_then([&document](const MaterialKeys& materials) {
        return validateObjects(document, materials);
    });
}

using ObjectMap = std::map<ObjectId, Entity>;

auto createDocumentObjects(const std::vector<SceneObjectDocument>& objects, SceneState& scene) -> Result<ObjectMap>
{
    auto entities = ObjectMap {};
    for (std::size_t index = 0; index < objects.size(); ++index)
    {
        const auto& object = objects[index];
        auto entity = scene.createEntity(object.id, {.name = object.name, .localTransform = object.localTransform});
        if (!entity)
        {
            return std::unexpected {contextualize(entity.error(), "objects[" + std::to_string(index) + "]")};
        }
        entities.emplace(object.id, std::move(*entity));
    }
    return entities;
}

struct ObjectRestoration
{
    const AssetLookup& lookup;
    SceneState& scene;
    MaterialId defaultMaterial {studioMaterialId};
};

auto attachDocumentMesh(const SceneMeshDocument& document, const Entity& entity, const ObjectRestoration& restoration)
    -> Result<void>
{
    auto mesh = getAsset<panda::resources::Mesh>(restoration.lookup, document.assetId, "mesh");
    if (!mesh)
    {
        return std::unexpected {mesh.error()};
    }
    auto attached = restoration.scene.setMesh(
        entity,
        MeshComponent {.mesh = std::move(*mesh),
                       .tint = document.tint,
                       .materialId = document.materialId.value_or(restoration.defaultMaterial)});
    if (!attached)
    {
        return std::unexpected {contextualize(attached.error(), "mesh")};
    }
    return {};
}

auto restoreCamera(const SceneObjectDocument& object, const Entity& entity, SceneState& scene) -> Result<void>
{
    if (!object.camera)
    {
        return {};
    }
    const auto result = scene.setCamera(entity, object.camera);
    if (!result)
    {
        return std::unexpected {contextualize(result.error(), "camera")};
    }
    return {};
}

auto restoreObjectComponents(const SceneObjectDocument& object,
                             const Entity& entity,
                             const ObjectRestoration& restoration) -> Result<void>
{
    if (object.mesh)
    {
        if (auto attached = attachDocumentMesh(*object.mesh, entity, restoration); !attached)
        {
            return attached;
        }
    }
    if (auto camera = restoreCamera(object, entity, restoration.scene); !camera)
    {
        return camera;
    }
    if (auto light = restoration.scene.setLight(entity, object.light); !light)
    {
        return std::unexpected {contextualize(light.error(), "light")};
    }
    return restoration.scene.setVisible(entity, object.visible);
}

auto restoreDefaultMaterial(const std::vector<SceneObjectDocument>& objects, SceneState& scene) -> Result<MaterialId>
{
    const auto hasLegacyMeshes = std::ranges::any_of(objects, [](const SceneObjectDocument& object) {
        return object.mesh && !object.mesh->materialId;
    });
    if (!hasLegacyMeshes)
    {
        return studioMaterialId;
    }
    const auto studio = expect(scene.getMaterial(studioMaterialId), "Restored scene has no Studio material");
    if (isDefaultMaterial(studio))
    {
        return studioMaterialId;
    }
    // Older files could use the original default values independently of the Studio entry.
    return scene.createMaterial(panda::rendering::Material {});
}

auto restoreComponents(const std::vector<SceneObjectDocument>& objects,
                       const ObjectMap& entities,
                       const AssetLookup& resolver,
                       SceneState& scene) -> Result<void>
{
    const auto defaultMaterial = restoreDefaultMaterial(objects, scene);
    if (!defaultMaterial)
    {
        return std::unexpected {contextualize(defaultMaterial.error(), "materials")};
    }
    const auto restoration =
        ObjectRestoration {.lookup = resolver, .scene = scene, .defaultMaterial = *defaultMaterial};
    for (std::size_t index = 0; index < objects.size(); ++index)
    {
        auto restored = restoreObjectComponents(objects[index], entities.at(objects[index].id), restoration);
        if (!restored)
        {
            return std::unexpected {contextualize(restored.error(), "objects[" + std::to_string(index) + "]")};
        }
    }
    return {};
}

auto restoreHierarchy(const std::vector<SceneObjectDocument>& objects, const ObjectMap& entities, SceneState& scene)
    -> Result<void>
{
    for (const auto& object : objects)
    {
        if (!object.parentId)
        {
            continue;
        }
        auto result = scene.setParent(entities.at(object.id), entities.at(*object.parentId), ReparentMode::KeepLocal);
        if (!result)
        {
            return std::unexpected {contextualize(result.error(), "objects.parentId")};
        }
    }
    return {};
}

auto restoreActiveCamera(const SceneDocument& document, const ObjectMap& entities, SceneState& scene) -> Result<void>
{
    if (!document.activeCameraId)
    {
        return {};
    }
    auto result = scene.setActiveCamera(entities.at(*document.activeCameraId));
    if (!result)
    {
        return std::unexpected {contextualize(result.error(), "activeCameraId")};
    }
    return {};
}

auto restoreEnvironment(const std::optional<SceneEnvironmentDocument>& document, const AssetLookup& lookup)
    -> Result<std::optional<panda::rendering::EnvironmentLighting>>
{
    if (!document)
    {
        return std::optional<panda::rendering::EnvironmentLighting> {};
    }
    auto diffuse = getAsset<panda::resources::Texture>(lookup,
                                                       document->diffuseIrradianceAssetId,
                                                       "environment.diffuseIrradianceAssetId");
    auto specular = getAsset<panda::resources::Texture>(lookup,
                                                        document->specularRadianceAssetId,
                                                        "environment.specularRadianceAssetId");
    if (!diffuse || !specular)
    {
        return std::unexpected {!diffuse ? diffuse.error() : specular.error()};
    }
    return std::optional {
        panda::rendering::EnvironmentLighting {.diffuseIrradiance = std::move(*diffuse),
                                               .specularRadiance = std::move(*specular)}
    };
}

auto restoreSkybox(const std::optional<AssetId>& assetId, const AssetLookup& lookup, SceneState& scene) -> Result<void>
{
    if (!assetId)
    {
        return {};
    }
    auto skybox = getAsset<panda::resources::Texture>(lookup, *assetId, "skybox");
    if (!skybox)
    {
        return std::unexpected {skybox.error()};
    }
    if (auto result = scene.setSkybox(std::move(*skybox)); !result)
    {
        return std::unexpected {contextualize(result.error(), "skybox")};
    }
    return {};
}

auto restoreSceneResources(const SceneDocument& document, const AssetLookup& lookup, SceneState& scene) -> Result<void>
{
    auto environment = restoreEnvironment(document.environment, lookup);
    if (!environment)
    {
        return std::unexpected {environment.error()};
    }
    if (auto result = scene.setEnvironment(std::move(*environment)); !result)
    {
        return std::unexpected {contextualize(result.error(), "environment")};
    }
    return restoreSkybox(document.skyboxAssetId, lookup, scene);
}

auto exportEnvironment(const std::optional<panda::rendering::EnvironmentLighting>& environment, AssetExport& assets)
    -> Result<std::optional<SceneEnvironmentDocument>>
{
    if (!environment)
    {
        return std::optional<SceneEnvironmentDocument> {};
    }
    auto diffuse = assets.identify(environment->diffuseIrradiance, "environment.diffuseIrradiance");
    auto specular = assets.identify(environment->specularRadiance, "environment.specularRadiance");
    if (!diffuse || !specular)
    {
        return std::unexpected {!diffuse ? diffuse.error() : specular.error()};
    }
    return std::optional {
        SceneEnvironmentDocument {.diffuseIrradianceAssetId = *diffuse, .specularRadianceAssetId = *specular}
    };
}

auto exportMaterials(const std::map<std::uint64_t, panda::rendering::Material>& materials, AssetExport& assets)
    -> Result<std::vector<SceneMaterialDocument>>
{
    auto records = std::vector<SceneMaterialDocument> {};
    records.reserve(materials.size());
    for (const auto& [id, material] : materials)
    {
        const auto record =
            materialToDocument(MaterialId {id}, material, assets, "materials[" + std::to_string(id) + "]");
        if (!record)
        {
            return std::unexpected {record.error()};
        }
        records.push_back(*record);
    }
    return records;
}

auto exportMesh(const std::optional<MeshComponent>& mesh, ObjectId objectId, AssetExport& assets)
    -> Result<std::optional<SceneMeshDocument>>
{
    if (!mesh)
    {
        return std::optional<SceneMeshDocument> {};
    }
    const auto path = "objects[" + std::to_string(objectId.getValue()) + "].mesh";
    return assets.identify(mesh->mesh, path).transform([&](AssetId id) {
        return std::optional {
            SceneMeshDocument {.assetId = id, .tint = mesh->tint, .materialId = mesh->materialId}
        };
    });
}
}

auto SceneDocumentAdapter::exportDocument(const Scene& scene) -> Result<SceneExport>
{
    return exportState(expect(scene._state, "Cannot use a moved-from Scene"));
}

auto SceneDocumentAdapter::toDocument(const Scene& scene) -> Result<SceneDocument>
{
    return exportDocument(scene).transform([](SceneExport result) {
        return std::move(result.document);
    });
}

auto SceneDocumentAdapter::validate(const SceneDocument& document) -> Result<void>
{
    return validateDocument(document);
}

auto SceneDocumentAdapter::exportState(const SceneState& scene) -> Result<SceneExport>
{
    auto assets = AssetExport {scene._assetIds};
    auto document = SceneDocument {};
    document.documentId = scene._documentId;
    document.settings = scene._settings;
    if (scene._activeCamera)
    {
        document.activeCameraId = scene._slots.at(*scene._activeCamera).objectId;
    }
    auto materials = exportMaterials(scene._materials, assets);
    if (!materials)
    {
        return std::unexpected {materials.error()};
    }
    document.materials = std::move(*materials);
    auto objects = exportObjects(scene, assets);
    if (!objects)
    {
        return std::unexpected {objects.error()};
    }
    document.objects = std::move(*objects);
    return exportSceneResources(scene, std::move(document), assets);
}

auto SceneDocumentAdapter::exportSceneResources(const SceneState& scene, SceneDocument document, AssetExport& assets)
    -> Result<SceneExport>
{
    auto environment = exportEnvironment(scene._environment, assets);
    if (!environment)
    {
        return std::unexpected {environment.error()};
    }
    document.environment = *environment;
    if (scene._skybox)
    {
        auto id = assets.identify(*scene._skybox, "skybox");
        if (!id)
        {
            return std::unexpected {id.error()};
        }
        document.skyboxAssetId = *id;
    }
    return SceneExport {.document = std::move(document), .assets = assets.release()};
}

auto SceneDocumentAdapter::exportObjects(const SceneState& scene, AssetExport& assets)
    -> Result<std::vector<SceneObjectDocument>>
{
    auto objects = std::vector<SceneObjectDocument> {};
    for (auto index = std::size_t {}; index < scene._slots.size(); ++index)
    {
        if (!scene._slots[index].alive)
        {
            continue;
        }
        auto object = toObjectDocument(scene, index, assets);
        if (!object)
        {
            return std::unexpected {object.error()};
        }
        objects.push_back(std::move(*object));
    }
    return objects;
}

auto SceneDocumentAdapter::toObjectDocument(const SceneState& scene, std::size_t index, AssetExport& assets)
    -> Result<SceneObjectDocument>
{
    const auto& slot = scene._slots.at(index);
    const auto objectId = expect(slot.objectId, "Live scene object has no ID");
    auto object = SceneObjectDocument {};
    object.id = objectId;
    object.name = slot.name;
    object.localTransform = slot.local;
    object.visible = slot.visible;
    object.parentId = slot.parent ? scene._slots.at(*slot.parent).objectId : std::nullopt;
    object.camera = slot.camera;
    object.light = slot.light;
    auto mesh = exportMesh(slot.mesh, objectId, assets);
    if (!mesh)
    {
        return std::unexpected {mesh.error()};
    }
    object.mesh = *mesh;
    return object;
}

auto SceneDocumentAdapter::restoreMaterials(const SceneDocument& document, const AssetLookup& lookup, SceneState& scene)
    -> Result<void>
{
    for (std::size_t index = 0; index < document.materials.size(); ++index)
    {
        auto material =
            materialFromDocument(document.materials[index], lookup, "materials[" + std::to_string(index) + "]");
        if (!material)
        {
            return std::unexpected {material.error()};
        }
        scene._materials.insert_or_assign(document.materials[index].id.getValue(), std::move(*material));
    }
    scene._nextMaterialId = MaterialId {1};
    while (scene._materials.contains(scene._nextMaterialId.getValue()) &&
           scene._nextMaterialId.getValue() < std::numeric_limits<std::uint64_t>::max())
    {
        scene._nextMaterialId = MaterialId {scene._nextMaterialId.getValue() + 1U};
    }
    return {};
}

namespace
{
auto indexAssets(const SceneAssets& assets, SceneAssetRegistry& ids) -> Result<AssetLookup>
{
    auto resolver = AssetLookup {};
    const auto invalid = std::ranges::find_if(assets, [&resolver, &ids](const auto& asset) {
        return !resolver.emplace(asset.id.getValue(), &asset).second || !ids.remember(asset);
    });
    if (invalid != assets.end())
    {
        return std::unexpected {
            invalidAt("assets",
                      "duplicate, zero or invalid asset entry for ID " + std::to_string(invalid->id.getValue()))};
    }
    return resolver;
}
}

auto SceneDocumentAdapter::fromDocument(const SceneDocument& document, const SceneAssets& assets) -> Result<Scene>
{
    if (auto valid = validateDocument(document); !valid)
    {
        return std::unexpected {valid.error()};
    }
    auto state = std::make_unique<SceneState>();
    auto lookup = indexAssets(assets, state->_assetIds);
    if (!lookup)
    {
        return std::unexpected {lookup.error()};
    }
    state->_documentId = document.documentId;
    if (auto restored = restoreState(document, *lookup, *state); !restored)
    {
        return std::unexpected {restored.error()};
    }
    auto scene = Scene {};
    scene._state = std::move(state);
    return scene;
}

auto SceneDocumentAdapter::restoreState(const SceneDocument& document, const AssetLookup& lookup, SceneState& state)
    -> Result<void>
{
    if (auto configured = state.setSettings(document.settings); !configured)
    {
        return std::unexpected {contextualize(configured.error(), "settings")};
    }
    if (auto materials = restoreMaterials(document, lookup, state); !materials)
    {
        return materials;
    }
    if (auto objects = restoreObjects(document, lookup, state); !objects)
    {
        return objects;
    }
    return restoreSceneResources(document, lookup, state);
}

auto SceneDocumentAdapter::restoreObjects(const SceneDocument& document, const AssetLookup& lookup, SceneState& scene)
    -> Result<void>
{
    auto entities = createDocumentObjects(document.objects, scene);
    if (!entities)
    {
        return std::unexpected {entities.error()};
    }
    if (auto components = restoreComponents(document.objects, *entities, lookup, scene); !components)
    {
        return components;
    }
    if (auto hierarchy = restoreHierarchy(document.objects, *entities, scene); !hierarchy)
    {
        return hierarchy;
    }
    return restoreActiveCamera(document, *entities, scene);
}
}
