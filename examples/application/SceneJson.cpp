#include "SceneJson.hpp"

#include <algorithm>
#include <cstdint>
#include <exception>
#include <expected>
#include <format>
#include <glm/ext/quaternion_float.hpp>
#include <glm/ext/vector_float3.hpp>
#include <glm/ext/vector_float4.hpp>
#include <initializer_list>
#include <nlohmann/adl_serializer.hpp>
#include <nlohmann/detail/macro_scope.hpp>
#include <nlohmann/json.hpp>  // IWYU pragma: keep
#include <nlohmann/json_fwd.hpp>
#include <optional>
#include <panda/base/Error.hpp>
#include <panda/base/StrongAlias.hpp>
#include <panda/math/Transform.hpp>
#include <panda/rendering/RenderView.hpp>
#include <panda/scene/ObjectId.hpp>
#include <panda/scene/Scene.hpp>
#include <set>
#include <stdexcept>
#include <string>
#include <string_view>
#include <type_traits>
#include <variant>
#include <vector>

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
        value = id.value();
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

namespace panda
{
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(ShadowSettings, resolution, depthBias, normalOffset)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(Transform, position, rotation, scale)
}

namespace panda::scene
{
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(SceneSettings, ambientColor, ambientIntensity, requestedSampleCount, backgroundColor)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(PerspectiveCamera, verticalFieldOfViewRadians, nearPlane, farPlane)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(OrthographicCamera, height, nearPlane, farPlane)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(DirectionalLight, color, intensity, shadow, shadowCoverageMeters)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(PointLight, color, intensity, range, shadow)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(
    SpotLight, color, intensity, range, innerConeAngleRadians, outerConeAngleRadians, shadow)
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

using CameraDocument = std::variant<PerspectiveCamera, OrthographicCamera>;

// ADL requires the customization in the associated namespace.
// NOLINTNEXTLINE(readability-identifier-naming, misc-use-anonymous-namespace)
static void to_json(nlohmann::json& value, const CameraDocument& camera)
{
    std::visit(
        [&value, &camera](const auto& lens) {
            value = lens;
            value["type"] = std::holds_alternative<PerspectiveCamera>(camera) ? "perspective" : "orthographic";
        },
        camera);
}

// ADL requires the customization in the associated namespace.
// NOLINTNEXTLINE(readability-identifier-naming, misc-use-anonymous-namespace)
static void from_json(const nlohmann::json& value, CameraDocument& camera)
{
    const auto type = value.at("type").get<std::string>();
    if (type == "perspective")
    {
        camera = value.get<PerspectiveCamera>();
    }
    else if (type == "orthographic")
    {
        camera = value.get<OrthographicCamera>();
    }
    else
    {
        throw std::invalid_argument {"unknown camera type"};
    }
}

// ADL requires the customization in the associated namespace.
// NOLINTNEXTLINE(readability-identifier-naming, misc-use-anonymous-namespace)
static void to_json(nlohmann::json& value, const Light& light)
{
    std::visit(
        [&value](const auto& component) {
            value = component;
            using Type = std::decay_t<decltype(component)>;
            if constexpr (std::is_same_v<Type, DirectionalLight>)
            {
                value["type"] = "directional";
            }
            else if constexpr (std::is_same_v<Type, PointLight>)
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
static void from_json(const nlohmann::json& value, Light& light)
{
    const auto type = value.at("type").get<std::string>();
    if (type == "directional")
    {
        light = value.get<DirectionalLight>();
    }
    else if (type == "point")
    {
        light = value.get<PointLight>();
    }
    else if (type == "spot")
    {
        light = value.get<SpotLight>();
    }
    else
    {
        throw std::invalid_argument {"unknown light type"};
    }
}

NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(
    SceneObjectDocument, id, name, parentId, localTransform, visible, mesh, camera, light)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(
    SceneDocument, version, documentId, settings, activeCameraId, environment, skyboxAssetId, materials, objects)
}

namespace panda::application
{
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(AssetDocument, id, type, source)

namespace
{
using Json = nlohmann::json;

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

void validateAssets(const std::vector<AssetDocument>& assets)
{
    auto ids = std::set<std::uint64_t> {};
    const auto invalid = std::ranges::any_of(assets, [&ids](const auto& asset) {
        return asset.type != "mesh" || asset.source.empty() || !ids.insert(asset.id.getValue()).second;
    });
    if (invalid)
    {
        throw std::invalid_argument {"asset entries need a unique ID, supported type and nonempty source"};
    }
}

auto sceneJson(const scene::SceneDocument& document) -> Json
{
    auto value = static_cast<Json>(document);
    value["schema"] = "panda.scene";
    return value;
}

auto parseScene(const Json& value) -> scene::SceneDocument
{
    requireKeys(value,
                {"schema",
                 "version",
                 "documentId",
                 "settings",
                 "activeCameraId",
                 "environment",
                 "skyboxAssetId",
                 "materials",
                 "objects"});
    if (value.at("schema") != "panda.scene")
    {
        throw std::invalid_argument {"unsupported scene schema"};
    }
    if (!value.at("version").is_number_unsigned() || value.at("version") != 1)
    {
        throw std::invalid_argument {"unsupported scene document version"};
    }
    return value.get<scene::SceneDocument>();
}

}

auto encodeApplicationDocument(const ApplicationDocument& document) -> Result<std::string>
{
    try
    {
        validateAssets(document.assets);
        return Json {
            {"schema",  "panda.example.application"},
            {"version", 1                          },
            {"scene",   sceneJson(document.scene)  },
            {"assets",  document.assets            }
        }
            .dump(2);
    }
    catch (const std::exception& error)
    {
        return std::unexpected {makeError(ErrorCode::InvalidArgument, error.what())};
    }
}

auto decodeApplicationDocument(std::string_view text) -> Result<ApplicationDocument>
{
    try
    {
        const auto value = Json::parse(text);
        requireKeys(value, {"schema", "version", "scene", "assets"});
        if (value.at("schema") != "panda.example.application" || value.at("version") != 1)
        {
            throw std::invalid_argument {"unsupported application document schema or version"};
        }
        auto document = ApplicationDocument {.scene = parseScene(value.at("scene")),
                                             .assets = value.at("assets").get<std::vector<AssetDocument>>()};
        validateAssets(document.assets);
        return document;
    }
    catch (const std::exception& error)
    {
        return std::unexpected {makeError(ErrorCode::InvalidArgument, error.what())};
    }
}
}
