// clang-format off
#include "VulkanHpp.hpp" // IWYU pragma: keep
#include <vulkan/vulkan.hpp>
// clang-format on

#include "RenderViewValidation.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <expected>
#include <glm/ext/matrix_float3x3.hpp>
#include <glm/ext/matrix_float4x4.hpp>
#include <glm/ext/vector_float3.hpp>
#include <glm/geometric.hpp>
#include <glm/gtc/constants.hpp>
#include <glm/gtc/matrix_access.hpp>
#include <glm/matrix.hpp>
#include <glm/vector_relational.hpp>
#include <limits>
#include <optional>
#include <panda/Error.hpp>
#include <panda/Overloaded.hpp>
#include <panda/geometry/VertexLayout.hpp>
#include <panda/rendering/RenderView.hpp>
#include <panda/rendering/SampleCount.hpp>
#include <panda/resources/Mesh.hpp>
#include <panda/resources/PixelFormat.hpp>
#include <panda/resources/Texture.hpp>
#include <span>
#include <variant>

#include "Math.hpp"
#include "resources/MeshResource.hpp"
#include "resources/TextureResource.hpp"
#include "resources/memory/MemoryPool.hpp"

namespace panda::core::vulkan::renderer
{
namespace
{
using panda::detail::isFinite;
constexpr auto minimumLightDirectionLengthSquared = 1.0e-12F;

auto isInvertible(const glm::mat4& matrix) -> bool
{
    const auto determinant = glm::determinant(matrix);
    return determinant != 0.0F && isFinite(glm::inverse(matrix));
}

auto isAffine(const glm::mat4& model) -> bool
{
    static constexpr auto tolerance = 1.0e-6F;
    const auto affineRow = glm::row(model, 3);
    return std::abs(affineRow.x) <= tolerance && std::abs(affineRow.y) <= tolerance &&
           std::abs(affineRow.z) <= tolerance && std::abs(affineRow.w - 1.0F) <= tolerance;
}

auto isRenderableModel(const glm::mat4& model) -> bool
{
    if (!isFinite(model) || !isAffine(model))
    {
        return false;
    }
    const auto linear = glm::mat3 {model};
    const auto normalMatrix = glm::transpose(glm::inverse(linear));
    return isFinite(normalMatrix);
}

auto isValidMaterial(const panda::rendering::Material& material) -> bool
{
    return (material.model == panda::rendering::MaterialModel::Lit ||
            material.model == panda::rendering::MaterialModel::Unlit) &&
           (material.renderFace == panda::rendering::RenderFace::Front ||
            material.renderFace == panda::rendering::RenderFace::Back ||
            material.renderFace == panda::rendering::RenderFace::Both) &&
           (material.alphaMode == panda::rendering::AlphaMode::Opaque ||
            material.alphaMode == panda::rendering::AlphaMode::Mask ||
            material.alphaMode == panda::rendering::AlphaMode::Blend) &&
           isFinite(material.baseColor) && material.baseColor.r >= 0.0F && material.baseColor.g >= 0.0F &&
           material.baseColor.b >= 0.0F && material.baseColor.a >= 0.0F && isFinite(material.emissive) &&
           material.emissive.r >= 0.0F && material.emissive.g >= 0.0F && material.emissive.b >= 0.0F &&
           std::isfinite(material.metallic) && std::isfinite(material.roughness) &&
           std::isfinite(material.normalScale) && std::isfinite(material.occlusionStrength) &&
           std::isfinite(material.alphaCutoff) && material.alphaCutoff >= 0.0F && material.alphaCutoff <= 1.0F;
}

auto hasAttribute(const panda::resources::Mesh& mesh, panda::geometry::VertexAttributeSemantic semantic) -> bool
{
    return ::panda::detail::MeshResource::getResource(mesh)->getLayout().hasVertexAttribute(semantic);
}

auto validateMeshDraw(const panda::rendering::MeshDraw& draw, const resources::MemoryPool& pool) -> Result<void>
{
    if (!draw.mesh.isValid() || !::panda::detail::MeshResource::getResource(draw.mesh)->belongsTo(pool))
    {
        return std::unexpected {
            makeError(ErrorCode::InvalidArgument, "Mesh draw requires a compatible vertex layout from this Engine")};
    }
    if (!hasAttribute(draw.mesh, panda::geometry::VertexAttributeSemantic::Position) ||
        (draw.material.model == panda::rendering::MaterialModel::Lit && !draw.material.shaderProgram.isValid() &&
         !hasAttribute(draw.mesh, panda::geometry::VertexAttributeSemantic::Normal)))
    {
        return std::unexpected {
            makeError(ErrorCode::InvalidArgument, "Mesh draw requires a compatible vertex layout from this Engine")};
    }
    return {};
}

auto isCompatibleTexture(const panda::resources::Texture& handle,
                         const resources::MemoryPool& pool,
                         const std::array<vk::Format, 2>& formats) -> bool
{
    if (!handle.isValid())
    {
        return true;
    }
    const auto& texture = *::panda::detail::TextureResource::getResource(handle);
    return texture.belongsTo(pool) && (texture.getUsage() & vk::ImageUsageFlagBits::eSampled) &&
           std::ranges::find(formats, texture.getFormat()) != formats.end();
}

auto validateSrgbMaps(const panda::rendering::MeshDraw& draw, const resources::MemoryPool& pool) -> Result<void>
{
    static constexpr auto formats = std::array {vk::Format::eR8G8B8A8Srgb, vk::Format::eB8G8R8A8Srgb};
    const auto hasUv = hasAttribute(draw.mesh, panda::geometry::VertexAttributeSemantic::TexCoord0);
    if ((!draw.material.baseColorTexture.isValid() || hasUv) &&
        isCompatibleTexture(draw.material.baseColorTexture, pool, formats) &&
        (!draw.material.emissiveTexture.isValid() || hasUv) &&
        isCompatibleTexture(draw.material.emissiveTexture, pool, formats))
    {
        return {};
    }
    return std::unexpected {makeError(ErrorCode::InvalidArgument,
                                      "Base-color and emissive maps require UVs and a sampled RGBA8 sRGB texture "
                                      "from this Engine")};
}

auto validateMetallicRoughnessTexture(const panda::rendering::MeshDraw& draw, const resources::MemoryPool& pool)
    -> Result<void>
{
    static constexpr auto formats = std::array {vk::Format::eR8G8B8A8Unorm, vk::Format::eB8G8R8A8Unorm};
    if (!draw.material.metallicRoughnessTexture.isValid() ||
        (draw.material.model == panda::rendering::MaterialModel::Lit &&
         hasAttribute(draw.mesh, panda::geometry::VertexAttributeSemantic::TexCoord0) &&
         isCompatibleTexture(draw.material.metallicRoughnessTexture, pool, formats)))
    {
        return {};
    }
    return std::unexpected {
        makeError(ErrorCode::InvalidArgument,
                  "Metallic-roughness map requires UVs and a sampled RGBA8 UNORM texture for a Lit material from "
                  "this Engine")};
}

auto validateNormalTexture(const panda::rendering::MeshDraw& draw, const resources::MemoryPool& pool) -> Result<void>
{
    static constexpr auto formats = std::array {vk::Format::eR8G8B8A8Unorm, vk::Format::eB8G8R8A8Unorm};
    if (!draw.material.normalTexture.isValid() || (draw.material.model == panda::rendering::MaterialModel::Lit &&
                                                   isCompatibleTexture(draw.material.normalTexture, pool, formats)))
    {
        return {};
    }
    return std::unexpected {
        makeError(ErrorCode::InvalidArgument,
                  "Normal map requires a sampled RGBA8 UNORM texture for a Lit material from this Engine")};
}

auto validateOcclusionTexture(const panda::rendering::MeshDraw& draw, const resources::MemoryPool& pool) -> Result<void>
{
    static constexpr auto formats = std::array {vk::Format::eR8G8B8A8Unorm, vk::Format::eB8G8R8A8Unorm};
    if (!draw.material.occlusionTexture.isValid() ||
        (draw.material.model == panda::rendering::MaterialModel::Lit &&
         hasAttribute(draw.mesh, panda::geometry::VertexAttributeSemantic::TexCoord0) &&
         isCompatibleTexture(draw.material.occlusionTexture, pool, formats)))
    {
        return {};
    }
    return std::unexpected {
        makeError(ErrorCode::InvalidArgument,
                  "Occlusion map requires UVs and a sampled RGBA8 UNORM texture for a Lit material from this "
                  "Engine")};
}

auto isUploadedTexture(const panda::resources::Texture& texture) -> bool
{
    return !texture.isValid() || ::panda::detail::TextureResource::getResource(texture)->isUploaded();
}

auto validateMaterialTexturesUploaded(const panda::rendering::Material& material) -> Result<void>
{
    const auto textures = std::array {&material.baseColorTexture,
                                      &material.metallicRoughnessTexture,
                                      &material.emissiveTexture,
                                      &material.normalTexture,
                                      &material.occlusionTexture};
    if (std::ranges::all_of(textures, [](const panda::resources::Texture* texture) {
            return isUploadedTexture(*texture);
        }))
    {
        return {};
    }
    return std::unexpected {makeError(ErrorCode::InvalidArgument, "Material texture has not been uploaded")};
}

using DrawValidation = Result<void> (*)(const panda::rendering::MeshDraw&, const resources::MemoryPool&);

auto validateDraws(const panda::rendering::RenderView& view, const resources::MemoryPool& pool, DrawValidation validate)
    -> Result<void>
{
    for (const auto& draw : view.meshes)
    {
        if (auto result = validate(draw, pool); !result)
        {
            return result;
        }
    }
    return {};
}

auto validateLightColorAndIntensity(glm::vec3 color, float intensity) -> Result<void>
{
    if (!isFinite(color) || !std::isfinite(intensity))
    {
        return std::unexpected {makeError(ErrorCode::InvalidArgument, "Light contains non-finite data")};
    }
    if (intensity < 0.0F || color.r < 0.0F || color.g < 0.0F || color.b < 0.0F)
    {
        return std::unexpected {makeError(ErrorCode::InvalidArgument, "Light color and intensity must be nonnegative")};
    }
    return {};
}

auto validateLightDirection(glm::vec3 direction) -> Result<void>
{
    if (!isFinite(direction))
    {
        return std::unexpected {makeError(ErrorCode::InvalidArgument, "Light direction contains non-finite data")};
    }
    const auto directionLengthSquared = glm::dot(direction, direction);
    if (!std::isfinite(directionLengthSquared) || directionLengthSquared <= minimumLightDirectionLengthSquared)
    {
        return std::unexpected {makeError(ErrorCode::InvalidArgument, "Light direction must be nonzero")};
    }
    return {};
}

auto validateLocalLightRange(float range) -> Result<void>
{
    if (!std::isfinite(range) || range <= 0.0F)
    {
        return std::unexpected {makeError(ErrorCode::InvalidArgument, "Local light range must be finite and positive")};
    }
    return {};
}

auto validateSpotCone(float innerConeAngleRadians, float outerConeAngleRadians) -> Result<void>
{
    if (!std::isfinite(innerConeAngleRadians) || !std::isfinite(outerConeAngleRadians) ||
        innerConeAngleRadians < 0.0F || outerConeAngleRadians <= innerConeAngleRadians ||
        outerConeAngleRadians > glm::half_pi<float>() ||
        std::cos(innerConeAngleRadians) <= std::cos(outerConeAngleRadians))
    {
        return std::unexpected {
            makeError(ErrorCode::InvalidArgument, "Spot cone angles must satisfy 0 <= inner < outer <= pi/2")};
    }
    return {};
}

auto validateLightPosition(glm::vec3 position) -> Result<void>
{
    if (!isFinite(position))
    {
        return std::unexpected {makeError(ErrorCode::InvalidArgument, "Local light position is non-finite")};
    }
    return {};
}

auto validateShadowSettings(const std::optional<panda::rendering::ShadowSettings>& shadow) -> Result<void>
{
    if (!shadow)
    {
        return {};
    }
    constexpr auto supportedResolutions = std::array {256U, 512U, 1024U, 2048U};
    const auto validResolution = !shadow->resolution || std::ranges::find(supportedResolutions, *shadow->resolution) !=
                                                            supportedResolutions.end();
    if (!validResolution || !std::isfinite(shadow->depthBias) || shadow->depthBias < 0.0F ||
        !std::isfinite(shadow->normalOffset) || shadow->normalOffset < 0.0F)
    {
        return std::unexpected {makeError(ErrorCode::InvalidArgument, "Shadow settings are invalid")};
    }
    return {};
}

auto validateDirectionalLight(const panda::rendering::DirectionalLight& light) -> Result<void>
{
    return validateLightColorAndIntensity(light.settings.color, light.settings.intensity)
        .and_then([&] {
            return validateLightDirection(light.direction);
        })
        .and_then([&] {
            return validateShadowSettings(light.settings.shadow);
        })
        .and_then([&] {
            if (light.settings.shadow &&
                (!std::isfinite(light.settings.shadowCoverageMeters) || light.settings.shadowCoverageMeters <= 0.0F))
            {
                return Result<void> {std::unexpected {
                    makeError(ErrorCode::InvalidArgument, "Directional shadow coverage must be finite and positive")}};
            }
            return Result<void> {};
        });
}

auto validatePointLight(const panda::rendering::PointLight& light) -> Result<void>
{
    return validateLightColorAndIntensity(light.settings.color, light.settings.intensity)
        .and_then([&] {
            return validateLightPosition(light.position);
        })
        .and_then([&] {
            return validateLocalLightRange(light.settings.rangeMeters);
        })
        .and_then([&] {
            return validateShadowSettings(light.settings.shadow);
        });
}

auto validateSpotLight(const panda::rendering::SpotLight& light) -> Result<void>
{
    return validateLightColorAndIntensity(light.settings.color, light.settings.intensity)
        .and_then([&] {
            return validateLightPosition(light.position);
        })
        .and_then([&] {
            return validateLightDirection(light.direction);
        })
        .and_then([&] {
            return validateLocalLightRange(light.settings.rangeMeters);
        })
        .and_then([&] {
            return validateSpotCone(light.settings.innerConeAngleRadians, light.settings.outerConeAngleRadians);
        })
        .and_then([&] {
            return validateShadowSettings(light.settings.shadow);
        });
}

auto validateLight(const panda::rendering::Light& light) -> Result<void>
{
    return std::visit(::panda::detail::Overloaded {[](const panda::rendering::DirectionalLight& value) {
                                                       return validateDirectionalLight(value);
                                                   },
                                                   [](const panda::rendering::PointLight& value) {
                                                       return validatePointLight(value);
                                                   },
                                                   [](const panda::rendering::SpotLight& value) {
                                                       return validateSpotLight(value);
                                                   }},
                      light);
}

auto isEnvironmentMap(const panda::resources::Texture& texture, const resources::MemoryPool& pool) -> bool
{
    return texture.isValid() && texture.getType() == panda::resources::TextureType::CubeMap &&
           texture.getFormat() == panda::resources::PixelFormat::Rgba16Float &&
           (texture.getUsage() & panda::resources::TextureUsage::Sampled) == panda::resources::TextureUsage::Sampled &&
           ::panda::detail::TextureResource::getResource(texture)->belongsTo(pool);
}

auto validateEnvironment(const std::optional<panda::rendering::EnvironmentLighting>& environment,
                         const resources::MemoryPool& pool) -> Result<void>
{
    if (!environment)
    {
        return {};
    }
    const auto& diffuse = environment->diffuseIrradiance;
    const auto& specular = environment->specularRadiance;
    if (!isEnvironmentMap(diffuse, pool) || diffuse.getMipLevels() != 1 || !isEnvironmentMap(specular, pool) ||
        specular.getMipLevels() < 2)
    {
        return std::unexpected {makeError(ErrorCode::InvalidArgument,
                                          "Environment lighting requires same-Engine sampled RGBA16F cubemaps "
                                          "with one diffuse mip and at least two specular mips")};
    }
    return {};
}

auto validateSkybox(const std::optional<panda::resources::Texture>& skybox, const resources::MemoryPool& pool)
    -> Result<void>
{
    if (!skybox)
    {
        return {};
    }
    if (!isEnvironmentMap(*skybox, pool))
    {
        return std::unexpected {
            makeError(ErrorCode::InvalidArgument, "Skybox requires a same-Engine sampled RGBA16F cubemap")};
    }
    return {};
}

auto isValidDrawInstance(const panda::rendering::DrawInstance& instance) -> bool
{
    return isRenderableModel(instance.modelMatrix) && isFinite(instance.tint) && instance.tint.r >= 0.0F &&
           instance.tint.g >= 0.0F && instance.tint.b >= 0.0F && instance.tint.a >= 0.0F;
}

auto isValidDrawInstanceSet(const panda::rendering::MeshDraw& draw) -> bool
{
    if (draw.instances.size() > std::numeric_limits<std::uint32_t>::max() ||
        (draw.instances.size() > 1 && draw.material.shaderProgram.isValid()))
    {
        return false;
    }
    const auto instances = std::span {draw.instances};
    if (instances.empty())
    {
        return true;
    }
    if (!isValidDrawInstance(instances.front()))
    {
        return false;
    }
    const auto mirrored = glm::determinant(glm::mat3 {instances.front().modelMatrix}) < 0.0F;
    return std::ranges::all_of(instances.subspan(1), [mirrored](const auto& instance) {
        return isValidDrawInstance(instance) && (glm::determinant(glm::mat3 {instance.modelMatrix}) < 0.0F) == mirrored;
    });
}

auto validateMeshDrawData(std::span<const panda::rendering::MeshDraw> draws) -> Result<void>
{
    if (std::ranges::any_of(draws, [&](const auto& draw) {
            return !isValidMaterial(draw.material) || !isValidDrawInstanceSet(draw);
        }))
    {
        return std::unexpected {makeError(ErrorCode::InvalidArgument,
                                          "Mesh draw contains invalid instance data, incompatible orientations, or "
                                          "an instanced custom shader")};
    }
    return {};
}

auto validateProceduralDrawData(std::span<const panda::rendering::ProceduralDraw> draws) -> Result<void>
{
    if (std::ranges::any_of(draws, [](const auto& draw) {
            return !isRenderableModel(draw.modelMatrix) || !isFinite(draw.tint) || draw.tint.r < 0.0F ||
                   draw.tint.g < 0.0F || draw.tint.b < 0.0F || draw.tint.a < 0.0F;
        }))
    {
        return std::unexpected {
            makeError(ErrorCode::InvalidArgument, "Procedural draw contains invalid transform or tint")};
    }
    return {};
}

}

auto validateRenderViewData(const panda::rendering::RenderView& view) -> Result<void>
{
    if (!isFinite(view.camera.viewProjection) || !isInvertible(view.camera.viewProjection) ||
        !isFinite(view.camera.position) || !isFinite(view.ambientColor) ||
        glm::any(glm::lessThan(view.ambientColor, glm::vec3 {0.0F})) || !std::isfinite(view.ambientIntensity) ||
        view.ambientIntensity < 0.0F || !std::isfinite(view.environmentIntensity) || view.environmentIntensity < 0.0F ||
        !isFinite(view.backgroundColor) || glm::any(glm::lessThan(view.backgroundColor, glm::vec3 {0.0F})))
    {
        return std::unexpected {
            makeError(ErrorCode::InvalidArgument, "Render view contains non-finite or singular data")};
    }
    for (const auto& light : view.lights)
    {
        if (auto result = validateLight(light); !result)
        {
            return result;
        }
    }
    if (auto valid = validateMeshDrawData(view.meshes); !valid)
    {
        return valid;
    }
    return validateProceduralDrawData(view.proceduralDraws);
}

auto validateRenderViewLightCount(const panda::rendering::RenderView& view, std::uint32_t maxLights) -> Result<void>
{
    if (view.lights.size() > maxLights)
    {
        return std::unexpected {
            makeError(ErrorCode::ResourceExhausted, "Render view light count exceeds the Engine maxLights budget")};
    }
    return {};
}

auto validateRenderViewMeshes(const panda::rendering::RenderView& view, const resources::MemoryPool& pool)
    -> Result<void>
{
    static constexpr std::array<DrawValidation, 5> validations {validateMeshDraw,
                                                                validateSrgbMaps,
                                                                validateMetallicRoughnessTexture,
                                                                validateNormalTexture,
                                                                validateOcclusionTexture};
    for (const auto validate : validations)
    {
        if (auto result = validateDraws(view, pool, validate); !result)
        {
            return result;
        }
    }
    return validateEnvironment(view.environment, pool).and_then([&] {
        return validateSkybox(view.skybox, pool);
    });
}

auto validateRenderViewTextures(const panda::rendering::RenderView& view) -> Result<void>
{
    for (const auto& draw : view.meshes)
    {
        if (auto result = validateMaterialTexturesUploaded(draw.material); !result)
        {
            return result;
        }
    }
    if (view.environment && (!isUploadedTexture(view.environment->diffuseIrradiance) ||
                             !isUploadedTexture(view.environment->specularRadiance)))
    {
        return std::unexpected {makeError(ErrorCode::InvalidArgument, "Environment cubemap has not been uploaded")};
    }
    if (view.skybox && !isUploadedTexture(*view.skybox))
    {
        return std::unexpected {makeError(ErrorCode::InvalidArgument, "Skybox cubemap has not been uploaded")};
    }
    return {};
}

auto validateRenderView(const panda::rendering::RenderView& view,
                        std::uint32_t maxLights,
                        const resources::MemoryPool& pool) -> Result<void>
{
    if (view.requestedSampleCount != panda::rendering::SampleCount::One &&
        view.requestedSampleCount != panda::rendering::SampleCount::Two &&
        view.requestedSampleCount != panda::rendering::SampleCount::Four)
    {
        return std::unexpected {makeError(ErrorCode::InvalidArgument, "Unknown render sample count")};
    }
    if (auto result = validateRenderViewLightCount(view, maxLights); !result)
    {
        return result;
    }
    if (auto result = validateRenderViewData(view); !result)
    {
        return result;
    }
    return validateRenderViewMeshes(view, pool);
}
}
