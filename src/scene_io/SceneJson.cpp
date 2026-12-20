#include <algorithm>
#include <cstdint>
#include <exception>
#include <expected>
#include <filesystem>
#include <format>
#include <glm/ext/quaternion_float.hpp>
#include <glm/ext/vector_float3.hpp>
#include <glm/ext/vector_float4.hpp>
#include <initializer_list>
#include <map>
#include <new>
#include <nlohmann/adl_serializer.hpp>
#include <nlohmann/detail/macro_scope.hpp>
#include <nlohmann/json.hpp>  // IWYU pragma: keep
#include <nlohmann/json_fwd.hpp>
#include <optional>
#include <panda/Error.hpp>
#include <panda/StrongAlias.hpp>
#include <panda/import/Import.hpp>
#include <panda/math/Transform.hpp>
#include <panda/rendering/Camera.hpp>
#include <panda/rendering/GraphicsProgram.hpp>
#include <panda/rendering/RenderView.hpp>
#include <panda/scene/ObjectId.hpp>
#include <panda/scene/Scene.hpp>
#include <set>
#include <stdexcept>
#include <string>
#include <string_view>
#include <tuple>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

#include "SceneAssetAccess.hpp"
#include "SceneDocument.hpp"
#include "SceneDocumentAdapter.hpp"
#include "SceneFileAssets.hpp"
#include "vulkan/resources/SceneAssetOrigin.hpp"

namespace nlohmann
{
template <typename Value>
struct adl_serializer<std::optional<Value>>
{
    // NOLINTNEXTLINE(readability-identifier-naming) nlohmann/json customization signature.
    static void to_json(json& target, const std::optional<Value>& value)
    {
        if (value)
        {
            target = *value;
        }
        else
        {
            target = nullptr;
        }
    }

    // NOLINTNEXTLINE(readability-identifier-naming) nlohmann/json customization signature.
    static void from_json(const json& value, std::optional<Value>& result)
    {
        result = from_json(value);
    }

    // NOLINTNEXTLINE(readability-identifier-naming) nlohmann/json customization signature.
    static auto from_json(const json& value) -> std::optional<Value>
    {
        if (value.is_null())
        {
            return std::nullopt;
        }
        return value.get<Value>();
    }
};

template <typename Value, typename Tag>
struct adl_serializer<panda::StrongAlias<Value, Tag>>
{
    // NOLINTNEXTLINE(readability-identifier-naming) nlohmann/json customization signature.
    static void to_json(json& value, const panda::StrongAlias<Value, Tag>& id)
    {
        value = id.getValue();
    }

    // NOLINTNEXTLINE(readability-identifier-naming) nlohmann/json customization signature.
    static void from_json(const json& value, panda::StrongAlias<Value, Tag>& result)
    {
        result = from_json(value);
    }

    // NOLINTNEXTLINE(readability-identifier-naming) nlohmann/json customization signature.
    static auto from_json(const json& value) -> panda::StrongAlias<Value, Tag>
    {
        if (!value.is_number_unsigned())
        {
            throw std::invalid_argument {"expected an unsigned integer asset or material ID"};
        }
        return panda::StrongAlias<Value, Tag> {value.get<Value>()};
    }
};

template <>
struct adl_serializer<panda::scene::DocumentId>
{
    // NOLINTNEXTLINE(readability-identifier-naming) nlohmann/json customization signature.
    static void to_json(json& value, const panda::scene::DocumentId& id)
    {
        value = std::format("{:016x}", id.getValue());
    }

    // NOLINTNEXTLINE(readability-identifier-naming) nlohmann/json customization signature.
    static void from_json(const json& value, panda::scene::DocumentId& result)
    {
        result = from_json(value);
    }

    // NOLINTNEXTLINE(readability-identifier-naming) nlohmann/json customization signature.
    static auto from_json(const json& value) -> panda::scene::DocumentId
    {
        const auto text = value.get<std::string>();
        const auto isHexDigit = [](char digit) {
            return (digit >= '0' && digit <= '9') || (digit >= 'a' && digit <= 'f');
        };
        if (text.size() != 16 || !std::ranges::all_of(text, isHexDigit))
        {
            throw std::invalid_argument {"documentId must contain 16 lowercase hexadecimal digits"};
        }
        return panda::scene::DocumentId {std::stoull(text, nullptr, 16)};
    }
};

template <>
struct adl_serializer<panda::scene::ObjectId>
{
    // NOLINTNEXTLINE(readability-identifier-naming) nlohmann/json customization signature.
    static void to_json(json& value, const panda::scene::ObjectId& id)
    {
        value = id.getValue();
    }

    // NOLINTNEXTLINE(readability-identifier-naming) nlohmann/json customization signature.
    static void from_json(const json& value, panda::scene::ObjectId& result)
    {
        result = from_json(value);
    }

    // NOLINTNEXTLINE(readability-identifier-naming) nlohmann/json customization signature.
    static auto from_json(const json& value) -> panda::scene::ObjectId
    {
        if (!value.is_number_unsigned())
        {
            throw std::invalid_argument {"expected an unsigned integer object ID"};
        }
        return panda::scene::ObjectId {value.get<std::uint64_t>()};
    }
};

template <>
struct adl_serializer<glm::vec3>
{
    // NOLINTNEXTLINE(readability-identifier-naming) nlohmann/json customization signature.
    static void to_json(json& value, const glm::vec3& vector)
    {
        value = json::array({vector.x, vector.y, vector.z});
    }

    // NOLINTNEXTLINE(readability-identifier-naming) nlohmann/json customization signature.
    static void from_json(const json& value, glm::vec3& vector)
    {
        if (!value.is_array() || value.size() != 3)
        {
            throw std::invalid_argument {"expected a three-number array"};
        }
        vector = {value.at(0).get<float>(), value.at(1).get<float>(), value.at(2).get<float>()};
    }
};

template <>
struct adl_serializer<glm::vec4>
{
    // NOLINTNEXTLINE(readability-identifier-naming) nlohmann/json customization signature.
    static void to_json(json& value, const glm::vec4& vector)
    {
        value = json::array({vector.x, vector.y, vector.z, vector.w});
    }

    // NOLINTNEXTLINE(readability-identifier-naming) nlohmann/json customization signature.
    static void from_json(const json& value, glm::vec4& vector)
    {
        if (!value.is_array() || value.size() != 4)
        {
            throw std::invalid_argument {"expected a four-number array"};
        }
        vector = {value.at(0).get<float>(),
                  value.at(1).get<float>(),
                  value.at(2).get<float>(),
                  value.at(3).get<float>()};
    }
};

template <>
struct adl_serializer<glm::quat>
{
    // NOLINTNEXTLINE(readability-identifier-naming) nlohmann/json customization signature.
    static void to_json(json& value, const glm::quat& rotation)
    {
        value = json::array({rotation.x, rotation.y, rotation.z, rotation.w});
    }

    // NOLINTNEXTLINE(readability-identifier-naming) nlohmann/json customization signature.
    static void from_json(const json& value, glm::quat& rotation)
    {
        if (!value.is_array() || value.size() != 4)
        {
            throw std::invalid_argument {"expected a four-number quaternion array"};
        }
        rotation = {value.at(3).get<float>(),
                    value.at(0).get<float>(),
                    value.at(1).get<float>(),
                    value.at(2).get<float>()};
    }
};
}

namespace panda::math
{
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(Transform, position, rotation, scale)
}

namespace panda::rendering
{
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(panda::rendering::ShadowSettings, resolution, depthBias, normalOffset)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(panda::rendering::PerspectiveLens, verticalFieldOfViewRadians, nearPlane, farPlane)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(panda::rendering::OrthographicLens, height, nearPlane, farPlane)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(
    panda::rendering::DirectionalLightSettings, color, intensity, shadow, shadowCoverageMeters)

// ADL requires the customization in the associated namespace.
// NOLINTNEXTLINE(readability-identifier-naming, misc-use-anonymous-namespace)
static void to_json(nlohmann::json& value, const panda::rendering::PointLightSettings& light)
{
    value = {
        {"color",     light.color      },
        {"intensity", light.intensity  },
        {"range",     light.rangeMeters},
        {"shadow",    light.shadow     }
    };
}

// ADL requires the customization in the associated namespace.
// NOLINTNEXTLINE(readability-identifier-naming, misc-use-anonymous-namespace)
static void from_json(const nlohmann::json& value, panda::rendering::PointLightSettings& light)
{
    value.at("color").get_to(light.color);
    value.at("intensity").get_to(light.intensity);
    value.at("range").get_to(light.rangeMeters);
    value.at("shadow").get_to(light.shadow);
}

// ADL requires the customization in the associated namespace.
// NOLINTNEXTLINE(readability-identifier-naming, misc-use-anonymous-namespace)
static void to_json(nlohmann::json& value, const panda::rendering::SpotLightSettings& light)
{
    value = {
        {"color",                 light.color                },
        {"intensity",             light.intensity            },
        {"range",                 light.rangeMeters          },
        {"innerConeAngleRadians", light.innerConeAngleRadians},
        {"outerConeAngleRadians", light.outerConeAngleRadians},
        {"shadow",                light.shadow               }
    };
}

// ADL requires the customization in the associated namespace.
// NOLINTNEXTLINE(readability-identifier-naming, misc-use-anonymous-namespace)
static void from_json(const nlohmann::json& value, panda::rendering::SpotLightSettings& light)
{
    value.at("color").get_to(light.color);
    value.at("intensity").get_to(light.intensity);
    value.at("range").get_to(light.rangeMeters);
    value.at("innerConeAngleRadians").get_to(light.innerConeAngleRadians);
    value.at("outerConeAngleRadians").get_to(light.outerConeAngleRadians);
    value.at("shadow").get_to(light.shadow);
}

// ADL requires the customization in the associated namespace.
// NOLINTNEXTLINE(readability-identifier-naming, misc-use-anonymous-namespace)
static void to_json(nlohmann::json& value, const panda::rendering::CameraLens& camera)
{
    std::visit(
        [&value, &camera](const auto& lens) {
            value = lens;
            value["type"] =
                std::holds_alternative<panda::rendering::PerspectiveLens>(camera) ? "perspective" : "orthographic";
        },
        camera);
}

// ADL requires the customization in the associated namespace.
// NOLINTNEXTLINE(readability-identifier-naming, misc-use-anonymous-namespace)
static void from_json(const nlohmann::json& value, panda::rendering::CameraLens& camera)
{
    const auto type = value.at("type").get<std::string>();
    if (type == "perspective")
    {
        camera = value.get<panda::rendering::PerspectiveLens>();
    }
    else if (type == "orthographic")
    {
        camera = value.get<panda::rendering::OrthographicLens>();
    }
    else
    {
        throw std::invalid_argument {"unknown camera type"};
    }
}

// ADL requires the customization in the associated namespace.
// NOLINTNEXTLINE(readability-identifier-naming, misc-use-anonymous-namespace)
static void to_json(nlohmann::json& value, const panda::scene::Light& light)
{
    std::visit(
        [&value](const auto& component) {
            value = component;
            using Type = std::decay_t<decltype(component)>;
            if constexpr (std::is_same_v<Type, panda::rendering::DirectionalLightSettings>)
            {
                value["type"] = "directional";
            }
            else if constexpr (std::is_same_v<Type, panda::rendering::PointLightSettings>)
            {
                value["type"] = "point";
            }
            else
            {
                value["type"] = "spot";
            }
        },
        light);
}

// ADL requires the customization in the associated namespace.
// NOLINTNEXTLINE(readability-identifier-naming, misc-use-anonymous-namespace)
static void from_json(const nlohmann::json& value, panda::scene::Light& light)
{
    const auto type = value.at("type").get<std::string>();
    if (type == "directional")
    {
        light = value.get<panda::rendering::DirectionalLightSettings>();
    }
    else if (type == "point")
    {
        light = value.get<panda::rendering::PointLightSettings>();
    }
    else if (type == "spot")
    {
        light = value.get<panda::rendering::SpotLightSettings>();
    }
    else
    {
        throw std::invalid_argument {"unknown light type"};
    }
}
}

namespace panda::scene
{
// ADL requires the customization in the associated namespace.
// NOLINTNEXTLINE(readability-identifier-naming, misc-use-anonymous-namespace)
static void to_json(nlohmann::json& value, const SceneSettings& settings)
{
    value = nlohmann::json {
        {"ambientColor",                settings.ambientColor               },
        {"ambientIntensity",            settings.ambientIntensity           },
        {"environmentIntensity",        settings.environmentIntensity       },
        {"screenSpaceOcclusionEnabled", settings.screenSpaceOcclusionEnabled},
        {"requestedSampleCount",        settings.requestedSampleCount       },
        {"backgroundColor",             settings.backgroundColor            }
    };
}

// ADL requires the customization in the associated namespace.
// NOLINTNEXTLINE(readability-identifier-naming, misc-use-anonymous-namespace)
static void from_json(const nlohmann::json& value, SceneSettings& settings)
{
    value.at("ambientColor").get_to(settings.ambientColor);
    value.at("ambientIntensity").get_to(settings.ambientIntensity);
    if (const auto environmentIntensity = value.find("environmentIntensity"); environmentIntensity != value.end())
    {
        environmentIntensity->get_to(settings.environmentIntensity);
    }
    if (const auto screenSpaceOcclusionEnabled = value.find("screenSpaceOcclusionEnabled");
        screenSpaceOcclusionEnabled != value.end())
    {
        screenSpaceOcclusionEnabled->get_to(settings.screenSpaceOcclusionEnabled);
    }
    value.at("requestedSampleCount").get_to(settings.requestedSampleCount);
    value.at("backgroundColor").get_to(settings.backgroundColor);
}
}

namespace panda::scene::detail
{
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(SceneMaterialDocument,
                                   id,
                                   model,
                                   baseColor,
                                   baseColorTextureAssetId,
                                   metallicRoughnessTextureAssetId,
                                   emissiveTextureAssetId,
                                   normalTextureAssetId,
                                   normalScale,
                                   emissive,
                                   metallic,
                                   roughness,
                                   renderFace,
                                   alphaMode,
                                   alphaCutoff,
                                   occlusionTextureAssetId,
                                   occlusionStrength,
                                   shaderProgramAssetId)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(SceneMeshDocument, assetId, tint, materialId)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(SceneEnvironmentDocument, diffuseIrradianceAssetId, specularRadianceAssetId)

NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(
    SceneObjectDocument, id, name, parentId, localTransform, visible, mesh, camera, light)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(
    SceneDocument, version, documentId, settings, activeCameraId, environment, skyboxAssetId, materials, objects)
}

namespace panda::scene
{
namespace
{
using Json = nlohmann::json;
using detail::AssetId;
using detail::SceneAssets;
using detail::SceneDocument;
using detail::SceneDocumentAdapter;

void requireKeys(const Json& value, std::initializer_list<std::string_view> keys)
{
    if (!value.is_object())
    {
        throw std::invalid_argument {"expected a JSON object"};
    }
    const auto items = value.items();
    const auto unknown = std::ranges::find_if(items, [keys](const auto& item) {
        return std::ranges::find(keys, item.key()) == keys.end();
    });
    if (unknown != items.end())
    {
        throw std::invalid_argument {"unknown field: " + unknown.key()};
    }
}

auto sceneDirectory(const std::filesystem::path& path) -> std::filesystem::path
{
    return std::filesystem::canonical(path.has_parent_path() ? path.parent_path() : std::filesystem::path {"."});
}

auto isPortablePath(const std::filesystem::path& path) -> bool
{
    return !path.empty() && !path.has_root_path() && std::ranges::none_of(path, [](const auto& part) {
        return part == "..";
    });
}

auto boundedModelPath(const std::filesystem::path& root, const std::filesystem::path& relative) -> std::filesystem::path
{
    if (!isPortablePath(relative))
    {
        throw std::invalid_argument {"Expected a relative model path beneath the scene directory"};
    }
    const auto file = std::filesystem::canonical(root / relative);
    if (!isPortablePath(file.lexically_relative(root)) || !std::filesystem::is_regular_file(file))
    {
        throw std::invalid_argument {"Model escapes the scene directory or is not a regular file"};
    }
    return file;
}

auto getOrigin(const detail::SceneResource& resource) -> const ::panda::detail::SceneAssetOrigin*
{
    return std::visit(
        []<typename Handle>(const Handle& handle) -> const ::panda::detail::SceneAssetOrigin* {
            if constexpr (!std::is_same_v<Handle, panda::rendering::GraphicsProgram>)
            {
                return ::panda::detail::SceneAssetAccess::getOrigin(handle);
            }
            else
            {
                return nullptr;
            }
        },
        resource);
}

auto encodeOrigin(const ::panda::detail::SceneAssetOrigin& origin, const std::filesystem::path& root) -> Json
{
    const auto relative = origin.file.lexically_relative(root);
    std::ignore = boundedModelPath(root, relative);
    const auto utf8 = relative.generic_u8string();
    return Json {
        {"file",     std::string {utf8.begin(), utf8.end()}},
        {"selector", origin.selector                       }
    };
}

auto encodeAssets(const SceneAssets& assets,
                  const std::filesystem::path& root,
                  std::map<std::uint64_t, AssetId>& canonicalIds) -> Result<Json>
{
    auto entries = Json::array();
    auto sourceIds = std::map<std::pair<std::filesystem::path, std::string>, AssetId> {};
    for (const auto& asset : assets)
    {
        const auto* origin = getOrigin(asset.resource);
        if (origin == nullptr)
        {
            return std::unexpected {
                makeError(ErrorCode::NotSerializable,
                          "Scene asset " + std::to_string(asset.id.getValue()) + " has no portable source")};
        }
        const auto key = std::pair {origin->file.lexically_normal(), origin->selector};
        const auto [source, inserted] = sourceIds.try_emplace(key, asset.id);
        canonicalIds.emplace(asset.id.getValue(), source->second);
        if (!inserted)
        {
            continue;
        }
        entries.push_back({
            {"id", source->second},
            {"source", encodeOrigin(*origin, root)}
        });
    }
    return entries;
}

void remapAssetId(std::optional<AssetId>& id, const std::map<std::uint64_t, AssetId>& canonicalIds)
{
    if (id)
    {
        id = canonicalIds.at(id->getValue());
    }
}

void remapAssetId(AssetId& id, const std::map<std::uint64_t, AssetId>& canonicalIds)
{
    id = canonicalIds.at(id.getValue());
}

void remapAssetIds(SceneDocument& document, const std::map<std::uint64_t, AssetId>& canonicalIds)
{
    remapAssetId(document.skyboxAssetId, canonicalIds);
    if (document.environment)
    {
        remapAssetId(document.environment->diffuseIrradianceAssetId, canonicalIds);
        remapAssetId(document.environment->specularRadianceAssetId, canonicalIds);
    }
    for (auto& material : document.materials)
    {
        remapAssetId(material.baseColorTextureAssetId, canonicalIds);
        remapAssetId(material.metallicRoughnessTextureAssetId, canonicalIds);
        remapAssetId(material.emissiveTextureAssetId, canonicalIds);
        remapAssetId(material.normalTextureAssetId, canonicalIds);
        remapAssetId(material.occlusionTextureAssetId, canonicalIds);
        remapAssetId(material.shaderProgramAssetId, canonicalIds);
    }
    for (auto& object : document.objects)
    {
        if (object.mesh)
        {
            remapAssetId(object.mesh->assetId, canonicalIds);
        }
    }
}

using ImportedModels = std::map<std::filesystem::path, import::ImportedAsset>;

auto findImportedResource(const import::ImportedAsset& model, std::string_view selector)
    -> Result<detail::SceneResource>
{
    if (const auto* mesh = model.findMesh(selector))
    {
        return mesh->mesh;
    }
    if (const auto* texture = model.findTexture(selector))
    {
        return texture->texture;
    }
    return std::unexpected {makeError(ErrorCode::InvalidArgument, "Missing model resource: " + std::string {selector})};
}

auto loadAsset(const Json& source, const Engine& engine, const std::filesystem::path& root, ImportedModels& models)
    -> Result<detail::SceneResource>
{
    requireKeys(source, {"file", "selector"});
    const auto name = source.at("file").get<std::string>();
    const auto relative = std::filesystem::path {
        std::u8string {name.begin(), name.end()}
    };
    const auto file = boundedModelPath(root, relative);
    auto model = models.find(file);
    if (model == models.end())
    {
        auto imported = import::loadModel(engine, root, file.lexically_relative(root));
        if (!imported)
        {
            return std::unexpected {imported.error()};
        }
        model = models.emplace(file, std::move(*imported)).first;
    }
    return findImportedResource(model->second, source.at("selector").get<std::string>());
}

auto readAssetId(const Json& entry, std::set<std::uint64_t>& ids) -> AssetId
{
    requireKeys(entry, {"id", "source"});
    const auto id = entry.at("id").get<AssetId>();
    if (id.getValue() == 0 || !ids.insert(id.getValue()).second)
    {
        throw std::invalid_argument {"assets need unique nonzero IDs"};
    }
    return id;
}

auto resolveAssets(const Json& entries, const Engine& engine, const std::filesystem::path& root) -> Result<SceneAssets>
{
    if (!entries.is_array())
    {
        throw std::invalid_argument {"assets must be an array"};
    }
    auto assets = SceneAssets {};
    auto ids = std::set<std::uint64_t> {};
    auto models = ImportedModels {};
    for (const auto& entry : entries)
    {
        const auto id = readAssetId(entry, ids);
        auto resource = loadAsset(entry.at("source"), engine, root, models);
        if (!resource)
        {
            auto error = std::move(resource.error());
            error.message = "Scene asset " + std::to_string(id.getValue()) + ": " + error.message;
            return std::unexpected {std::move(error)};
        }
        assets.push_back({.id = id, .resource = std::move(*resource)});
    }
    return assets;
}

auto sceneJson(const SceneDocument& document) -> Json
{
    auto value = static_cast<Json>(document);
    value["schema"] = "panda.scene";
    return value;
}

auto parseScene(const Json& value) -> SceneDocument
{
    requireKeys(value,
                {"schema",
                 "version",
                 "documentId",
                 "settings",
                 "activeCameraId",
                 "environment",
                 "skyboxAssetId",
                 "assets",
                 "materials",
                 "objects"});
    if (value.at("schema") != "panda.scene")
    {
        throw std::invalid_argument {"unsupported scene schema"};
    }
    if (!value.at("version").is_number_unsigned() || (value.at("version") != 1 && value.at("version") != 2))
    {
        throw std::invalid_argument {"unsupported scene document version"};
    }
    auto document = value.get<SceneDocument>();
    if (document.version == 2 && (!value.at("settings").contains("environmentIntensity") ||
                                  !value.at("settings").contains("screenSpaceOcclusionEnabled")))
    {
        throw std::invalid_argument {"version 2 scene settings require environment intensity and screen-space AO"};
    }
    return document;
}

auto decodeScene(const Engine& engine, const std::filesystem::path& path, std::string_view json) -> Result<Scene>
{
    try
    {
        const auto value = Json::parse(json);
        const auto document = parseScene(value);
        const auto valid = SceneDocumentAdapter::validate(document);
        if (!valid)
        {
            return std::unexpected {valid.error()};
        }
        return resolveAssets(value.at("assets"), engine, sceneDirectory(path)).and_then([&](const auto& assets) {
            return SceneDocumentAdapter::fromDocument(document, assets);
        });
    }
    catch (const nlohmann::json::parse_error& error)
    {
        return std::unexpected {makeError(ErrorCode::InvalidArgument, error.what())};
    }
    catch (const nlohmann::json::type_error& error)
    {
        return std::unexpected {makeError(ErrorCode::InvalidArgument, error.what())};
    }
    catch (const nlohmann::json::out_of_range& error)
    {
        return std::unexpected {makeError(ErrorCode::InvalidArgument, error.what())};
    }
}

}

auto detail::encodeSceneFile(const Scene& scene, const std::filesystem::path& path) -> Result<std::string>
{
    try
    {
        const auto snapshot = SceneDocumentAdapter::exportDocument(scene);
        if (!snapshot)
        {
            return std::unexpected {snapshot.error()};
        }
        auto canonicalIds = std::map<std::uint64_t, AssetId> {};
        auto assets = encodeAssets(snapshot->assets, sceneDirectory(path), canonicalIds);
        if (!assets)
        {
            return std::unexpected {assets.error()};
        }
        auto document = snapshot->document;
        remapAssetIds(document, canonicalIds);
        auto json = sceneJson(document);
        json["assets"] = std::move(*assets);
        return json.dump(2);
    }
    catch (const std::exception& error)
    {
        return std::unexpected {makeError(ErrorCode::NotSerializable, error.what())};
    }
}

auto detail::decodeSceneFile(const Engine& engine, const std::filesystem::path& path, std::string_view json)
    -> Result<Scene>
{
    try
    {
        return decodeScene(engine, path, json);
    }
    catch (const std::invalid_argument& error)
    {
        return std::unexpected {makeError(ErrorCode::InvalidArgument, error.what())};
    }
    catch (const std::bad_alloc& error)
    {
        return std::unexpected {makeError(ErrorCode::ResourceExhausted, error.what())};
    }
    catch (const std::length_error& error)
    {
        return std::unexpected {makeError(ErrorCode::ResourceExhausted, error.what())};
    }
    catch (const std::exception& error)
    {
        return std::unexpected {makeError(ErrorCode::BackendFailure, error.what())};
    }
}

}
