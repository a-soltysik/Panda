// clang-format off
#include <panda/Error.hpp>
#include "VulkanHpp.hpp" // IWYU pragma: keep
#include <vulkan/vulkan.hpp>
// clang-format on

#include "renderer/FrameBuffers.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <glm/ext/matrix_float4x4.hpp>
#include <glm/ext/vector_float2.hpp>
#include <glm/ext/vector_float3.hpp>
#include <glm/geometric.hpp>
#include <glm/gtc/matrix_access.hpp>
#include <glm/matrix.hpp>
#include <iterator>
#include <limits>
#include <memory>
#include <numbers>
#include <optional>
#include <panda/Overloaded.hpp>
#include <panda/rendering/RenderView.hpp>
#include <panda/resources/Buffer.hpp>
#include <span>
#include <utility>
#include <variant>
#include <vector>

#include "Math.hpp"
#include "renderer/ShaderData.hpp"
#include "renderer/ShadowAtlas.hpp"
#include "resources/BufferResource.hpp"
#include "resources/memory/MemoryPool.hpp"

namespace panda::core::vulkan::renderer
{
namespace
{
constexpr auto brdfLookupSize = static_cast<std::uint32_t>(PANDA_BRDF_LOOKUP_SIZE);
constexpr auto brdfIntegrationSamples = std::uint32_t {128};

auto makeBrdfHalfDirection(float alphaSquared, std::uint32_t sample) -> glm::vec3
{
    const auto angle =
        2.0F * std::numbers::pi_v<float> * static_cast<float>(sample) / static_cast<float>(brdfIntegrationSamples);
    const auto radialSample = ::panda::detail::radicalInverse(sample);
    const auto normalHalf = std::sqrt((1.0F - radialSample) / (1.0F + ((alphaSquared - 1.0F) * radialSample)));
    const auto tangentHalf = std::sqrt(std::max(1.0F - (normalHalf * normalHalf), 0.0F));
    return {tangentHalf * std::cos(angle), tangentHalf * std::sin(angle), normalHalf};
}

auto integrateBrdfSample(float normalView, float alpha, const glm::vec3& view, const glm::vec3& halfDirection)
    -> glm::vec2
{
    const auto viewHalf = std::max(glm::dot(view, halfDirection), 0.0F);
    const auto light = glm::normalize((2.0F * viewHalf) * halfDirection - view);
    const auto normalLight = std::max(light.z, 0.0F);
    if (normalLight <= 0.0F)
    {
        return {};
    }
    const auto geometryK = alpha / 2.0F;
    const auto geometryView = normalView / ((normalView * (1.0F - geometryK)) + geometryK);
    const auto geometryLight = normalLight / ((normalLight * (1.0F - geometryK)) + geometryK);
    const auto halfView = std::max(glm::dot(halfDirection, view), 0.0F);
    const auto visibility = (geometryView * geometryLight * halfView) / (halfDirection.z * normalView);
    const auto fresnel = std::pow(1.0F - halfView, 5.0F);
    return {(1.0F - fresnel) * visibility, fresnel * visibility};
}

auto integrateBrdf(float normalView, float roughness) -> glm::vec2
{
    const auto alpha = roughness * roughness;
    const auto alphaSquared = alpha * alpha;
    const auto view = glm::vec3 {std::sqrt(std::max(1.0F - (normalView * normalView), 0.0F)), 0.0F, normalView};
    auto integrated = glm::vec2 {};
    for (auto sample = std::uint32_t {}; sample < brdfIntegrationSamples; ++sample)
    {
        integrated += integrateBrdfSample(normalView, alpha, view, makeBrdfHalfDirection(alphaSquared, sample));
    }
    return integrated / static_cast<float>(brdfIntegrationSamples);
}

auto brdfLookupValue(std::uint32_t roughnessIndex, std::uint32_t viewIndex) -> glm::vec2
{
    const auto roughness = static_cast<float>(roughnessIndex) / static_cast<float>(brdfLookupSize - 1U);
    const auto normalView = static_cast<float>(viewIndex) / static_cast<float>(brdfLookupSize - 1U);
    return integrateBrdf(std::max(normalView, 0.001F), std::max(roughness, 0.045F));
}

void appendBrdfLookupRow(std::vector<glm::vec2>& result, std::uint32_t roughnessIndex)
{
    for (auto viewIndex = std::uint32_t {}; viewIndex < brdfLookupSize; ++viewIndex)
    {
        result.push_back(brdfLookupValue(roughnessIndex, viewIndex));
    }
}

auto brdfLookup() -> const std::vector<glm::vec2>&
{
    static const auto values = [] {
        auto result = std::vector<glm::vec2> {};
        result.reserve(static_cast<std::size_t>(brdfLookupSize) * brdfLookupSize);
        for (auto roughnessIndex = std::uint32_t {}; roughnessIndex < brdfLookupSize; ++roughnessIndex)
        {
            appendBrdfLookupRow(result, roughnessIndex);
        }
        return result;
    }();
    return values;
}

auto shadowViewStride(std::uint64_t alignment) -> std::uint64_t
{
    static constexpr auto matrixSize = sizeof(glm::mat4);
    const auto effectiveAlignment = std::max(alignment, std::uint64_t {1});
    return matrixSize + ((effectiveAlignment - (matrixSize % effectiveAlignment)) % effectiveAlignment);
}

auto makeDrawInstanceData(const panda::rendering::DrawInstance& instance,
                          const panda::rendering::Material& material,
                          std::uint32_t materialIndex) -> DrawInstanceData
{
    const auto normalMatrix = glm::transpose(glm::inverse(glm::mat3 {instance.modelMatrix}));
    return {
        .modelMatrix = instance.modelMatrix,
        .normalColumns = {glm::vec4 {glm::column(normalMatrix, 0), 0.0F},
                          glm::vec4 {glm::column(normalMatrix, 1), 0.0F},
                          glm::vec4 {glm::column(normalMatrix, 2), 0.0F}},
        .tint = instance.tint * material.baseColor,
        .materialIndex = materialIndex
    };
}

auto makeFrameUniform(const panda::rendering::RenderView& view, std::uint32_t lightCount) -> FrameUniform
{
    return FrameUniform {
        .viewProjection = view.camera.viewProjection,
        .cameraPosition = glm::vec4 {view.camera.position, 1.0F},
        .ambient = glm::vec4 {view.ambientColor, view.ambientIntensity},
        .lightInfo = glm::uvec4 {lightCount, 0U, 0U, 0U},
        .inverseViewProjection = glm::inverse(view.camera.viewProjection),
        .environment =
            glm::vec4 {view.environmentIntensity, view.screenSpaceOcclusionEnabled ? 1.0F : 0.0F, 0.0F, 0.0F}
    };
}

auto makeDirectionalLightRecord(const panda::rendering::DirectionalLight& light,
                                std::uint32_t shadowViewIndex,
                                std::uint32_t shadowViewCount) -> LightRecord
{
    return LightRecord {
        .positionRange = {},
        .directionOuterConeCos = glm::vec4 {glm::normalize(light.direction), 0.0F},
        .colorIntensity = glm::vec4 {light.settings.color, light.settings.intensity},
        .innerConeCos = 0.0F,
        .type = static_cast<std::uint32_t>(ShaderLightType::Directional),
        .shadowViewIndex = shadowViewIndex,
        .shadowViewCount = shadowViewCount
    };
}

auto makePointLightRecord(const panda::rendering::PointLight& light,
                          std::uint32_t shadowViewIndex,
                          std::uint32_t shadowViewCount) -> LightRecord
{
    return LightRecord {
        .positionRange = glm::vec4 {light.position, light.settings.rangeMeters},
        .directionOuterConeCos = {},
        .colorIntensity = glm::vec4 {light.settings.color, light.settings.intensity},
        .innerConeCos = 0.0F,
        .type = static_cast<std::uint32_t>(ShaderLightType::Point),
        .shadowViewIndex = shadowViewIndex,
        .shadowViewCount = shadowViewCount
    };
}

auto makeSpotLightRecord(const panda::rendering::SpotLight& light,
                         std::uint32_t shadowViewIndex,
                         std::uint32_t shadowViewCount) -> LightRecord
{
    return LightRecord {
        .positionRange = glm::vec4 {light.position,                  light.settings.rangeMeters                    },
        .directionOuterConeCos =
            glm::vec4 {glm::normalize(light.direction), std::cos(light.settings.outerConeAngleRadians)},
        .colorIntensity = glm::vec4 {light.settings.color,            light.settings.intensity                      },
        .innerConeCos = std::cos(light.settings.innerConeAngleRadians),
        .type = static_cast<std::uint32_t>(ShaderLightType::Spot),
        .shadowViewIndex = shadowViewIndex,
        .shadowViewCount = shadowViewCount
    };
}

auto makeLightRecord(const panda::rendering::Light& light, std::uint32_t shadowViewIndex, std::uint32_t shadowViewCount)
    -> LightRecord
{
    return std::visit(
        ::panda::detail::Overloaded {[=](const panda::rendering::DirectionalLight& value) {
                                         return makeDirectionalLightRecord(value, shadowViewIndex, shadowViewCount);
                                     },
                                     [=](const panda::rendering::PointLight& value) {
                                         return makePointLightRecord(value, shadowViewIndex, shadowViewCount);
                                     },
                                     [=](const panda::rendering::SpotLight& value) {
                                         return makeSpotLightRecord(value, shadowViewIndex, shadowViewCount);
                                     }},
        light);
}

auto makeMaterialRecord(const panda::rendering::MeshDraw& draw) -> MaterialRecord
{
    const auto& material = draw.material;
    return MaterialRecord {
        .metallic = std::clamp(material.metallic, 0.0F, 1.0F),
        .roughness = std::clamp(material.roughness, 0.0F, 1.0F),
        .isLit = material.model == panda::rendering::MaterialModel::Lit ? 1U : 0U,
        .renderFace = static_cast<std::uint32_t>(material.renderFace),
        .alphaCutoff = material.alphaCutoff,
        .hasBaseColorTexture = material.baseColorTexture.isValid() ? 1U : 0U,
        .hasMetallicRoughnessTexture = material.metallicRoughnessTexture.isValid() ? 1U : 0U,
        .hasEmissiveTexture = material.emissiveTexture.isValid() ? 1U : 0U,
        .emissiveAndNormalScale = glm::vec4 {material.emissive, material.normalScale},
        .hasOcclusionTexture = material.occlusionTexture.isValid() ? 1U : 0U,
        .occlusionStrength = std::clamp(material.occlusionStrength, 0.0F, 1.0F),
        .depthTest = draw.depthTest ? 1U : 0U
    };
}

auto makeShadowRecord(const ShadowAtlasView& view) -> ShadowRecord
{
    const auto resolution = static_cast<float>(view.tile.resolution);
    return {
        .viewProjection = view.viewProjection,
        .atlasScaleBias = glm::vec4 {resolution / static_cast<float>(shadowAtlasExtent),
                                     resolution / static_cast<float>(shadowAtlasExtent),
                                     static_cast<float>(view.tile.x) / static_cast<float>(shadowAtlasExtent),
                                     static_cast<float>(view.tile.y) / static_cast<float>(shadowAtlasExtent)                                         },
        .shadowParameters = glm::vec4 {view.depthBias,                                     view.normalOffset, static_cast<float>(view.tile.layer), 0.0F}
    };
}

auto makeShadowViewMatrices(const ShadowAtlasPlan& plan,
                            std::uint64_t stride,
                            std::optional<glm::mat4> environmentDepthViewProjection) -> std::vector<std::byte>
{
    const auto viewCount = plan.views.size() + static_cast<std::size_t>(environmentDepthViewProjection.has_value());
    auto matrices = std::vector<std::byte>(stride * viewCount);
    for (auto index = std::size_t {}; index < plan.views.size(); ++index)
    {
        const auto matrixBytes = std::as_bytes(std::span {&plan.views.at(index).viewProjection, std::size_t {1}});
        auto destination = std::span {matrices}.subspan(index * stride, matrixBytes.size());
        std::ranges::copy(matrixBytes, destination.begin());
    }
    if (environmentDepthViewProjection)
    {
        const auto cameraMatrixBytes = std::as_bytes(std::span {&*environmentDepthViewProjection, std::size_t {1}});
        auto cameraDestination = std::span {matrices}.subspan(plan.views.size() * stride, cameraMatrixBytes.size());
        std::ranges::copy(cameraMatrixBytes, cameraDestination.begin());
    }
    return matrices;
}
}

FrameBuffers::FrameBuffers(const vk::raii::Device& device,
                           resources::MemoryPool& pool,
                           const vk::PhysicalDeviceLimits& limits,
                           std::size_t frameCount)
    : _device {device},
      _pool {pool},
      _maxStorageBufferRange {limits.maxStorageBufferRange},
      _shadowViewStride {shadowViewStride(limits.minUniformBufferOffsetAlignment)},
      _frames(frameCount)
{
}

auto FrameBuffers::descriptors(std::size_t index) const -> FrameBufferDescriptors
{
    const auto& frame = _frames.at(index);
    return {
        .uniform = {.buffer = frame.uniformBuffer->getNative(),    .range = sizeof(FrameUniform)        },
        .material = {.buffer = frame.materialBuffer->getNative(),   .range = frame.materialBufferCapacity},
        .lights = {.buffer = frame.lightBuffer->getNative(),      .range = frame.lightBufferCapacity   },
        .shadows = {.buffer = frame.shadowBuffer->getNative(),     .range = frame.shadowBufferCapacity  },
        .shadowView = {.buffer = frame.shadowViewBuffer->getNative(), .range = sizeof(glm::mat4)           },
        .brdfLookup = {.buffer = frame.brdfLookupBuffer->getNative(),
                    .range = sizeof(glm::vec2) * brdfLookupSize * brdfLookupSize                        }
    };
}

auto FrameBuffers::meshInstanceBuffer(std::size_t index) const -> vk::Buffer
{
    return _frames.at(index).meshInstanceBuffer->getNative();
}

auto FrameBuffers::meshInstanceOffset(std::size_t index, std::size_t drawIndex) const -> vk::DeviceSize
{
    return _frames.at(index).meshInstanceOffsets.at(drawIndex);
}

auto FrameBuffers::shadowViewOffset(std::uint32_t index) const noexcept -> std::uint32_t
{
    return static_cast<std::uint32_t>(index * _shadowViewStride);
}

auto FrameBuffers::initializeFrameBuffers() -> std::expected<void, Error>
{
    for (auto& frame : _frames)
    {
        if (const auto initialized = initializeFrameBuffersForSlot(frame); !initialized)
        {
            return initialized;
        }
    }
    return {};
}

auto FrameBuffers::initializeFrameBuffersForSlot(FrameResources& frame) -> Result<void>
{
    return createUploadBuffer(sizeof(FrameUniform), vk::BufferUsageFlagBits::eUniformBuffer)
        .transform([&](auto buffer) {
            frame.uniformBuffer = std::move(buffer);
        })
        .and_then([&] {
            return ensureMaterialBuffer(frame, 0);
        })
        .and_then([&] {
            return ensureLightBuffer(frame, 0);
        })
        .and_then([&] {
            return ensureShadowRecordBuffer(frame, 1);
        })
        .and_then([&] {
            return ensureShadowViewBuffer(frame, 1);
        })
        .and_then([&] {
            return createUploadBuffer(sizeof(glm::vec2) * brdfLookupSize * brdfLookupSize,
                                      vk::BufferUsageFlagBits::eStorageBuffer);
        })
        .transform([&](auto buffer) {
            frame.brdfLookupBuffer = std::move(buffer);
        })
        .and_then([&] {
            return frame.brdfLookupBuffer->writeMapped(0, std::as_bytes(std::span {brdfLookup()}));
        });
}

auto FrameBuffers::createUploadBuffer(vk::DeviceSize size, vk::BufferUsageFlagBits usage)
    -> std::expected<std::shared_ptr<::panda::detail::BufferResource>, Error>
{
    return ::panda::detail::BufferResource::createNative(
        _device,
        _pool,
        ::panda::detail::BufferResourceCreateInfo {.size = size,
                                                   .usage = usage,
                                                   .memory = ::panda::detail::BufferMemoryIntent::Upload});
}

auto FrameBuffers::writeFrameUniform(FrameResources& frame,
                                     const panda::rendering::RenderView& view,
                                     std::uint32_t lightCount) -> std::expected<void, Error>
{
    const auto uniform = makeFrameUniform(view, lightCount);
    return frame.uniformBuffer->writeMapped(0, std::as_bytes(std::span {&uniform, std::size_t {1}}));
}

auto FrameBuffers::ensureBufferCapacity(std::shared_ptr<::panda::detail::BufferResource>& buffer,
                                        std::uint64_t& capacity,
                                        std::uint64_t requiredCapacity,
                                        vk::BufferUsageFlagBits usage) -> std::expected<void, Error>
{
    if (capacity >= requiredCapacity)
    {
        return {};
    }
    return createUploadBuffer(requiredCapacity, usage).transform([&](auto replacement) {
        buffer = std::move(replacement);
        capacity = requiredCapacity;
    });
}

auto FrameBuffers::ensureLightBuffer(FrameResources& frame, std::size_t lightCount) -> std::expected<void, Error>
{
    if (lightCount > _maxStorageBufferRange / sizeof(LightRecord))
    {
        return std::unexpected {
            makeError(ErrorCode::ResourceExhausted, "Render view light count exceeds storage-buffer limits")};
    }
    const auto capacity = sizeof(LightRecord) * std::max<std::size_t>(lightCount, 1U);
    return ensureBufferCapacity(frame.lightBuffer,
                                frame.lightBufferCapacity,
                                capacity,
                                vk::BufferUsageFlagBits::eStorageBuffer);
}

auto FrameBuffers::ensureShadowBuffers(FrameResources& frame,
                                       std::size_t shadowViewCount,
                                       bool includeEnvironmentDepthView) -> std::expected<void, Error>
{
    const auto bufferCount = std::max<std::size_t>(shadowViewCount, 1U);
    const auto viewBufferCount = shadowViewCount + static_cast<std::size_t>(includeEnvironmentDepthView);
    if (bufferCount > _maxStorageBufferRange / sizeof(ShadowRecord) ||
        (viewBufferCount > 0 && (viewBufferCount - 1U) > std::numeric_limits<std::uint32_t>::max() / _shadowViewStride))
    {
        return std::unexpected {makeError(ErrorCode::ResourceExhausted, "Shadow views exceed Vulkan buffer limits")};
    }
    return ensureShadowRecordBuffer(frame, bufferCount).and_then([&] {
        return ensureShadowViewBuffer(frame, std::max<std::size_t>(viewBufferCount, 1U));
    });
}

auto FrameBuffers::ensureShadowRecordBuffer(FrameResources& frame, std::size_t bufferCount)
    -> std::expected<void, Error>
{
    const auto capacity = sizeof(ShadowRecord) * bufferCount;
    return ensureBufferCapacity(frame.shadowBuffer,
                                frame.shadowBufferCapacity,
                                capacity,
                                vk::BufferUsageFlagBits::eStorageBuffer);
}

auto FrameBuffers::ensureShadowViewBuffer(FrameResources& frame, std::size_t bufferCount) -> std::expected<void, Error>
{
    const auto capacity = _shadowViewStride * bufferCount;
    return ensureBufferCapacity(frame.shadowViewBuffer,
                                frame.shadowViewBufferCapacity,
                                capacity,
                                vk::BufferUsageFlagBits::eUniformBuffer);
}

auto FrameBuffers::ensureMaterialBuffer(FrameResources& frame, std::size_t drawCount) -> std::expected<void, Error>
{
    if (drawCount > _maxStorageBufferRange / sizeof(MaterialRecord))
    {
        return std::unexpected {
            makeError(ErrorCode::ResourceExhausted, "Mesh draw count exceeds material storage buffer limits")};
    }
    const auto capacity = sizeof(MaterialRecord) * std::max<std::size_t>(drawCount, 1U);
    return ensureBufferCapacity(frame.materialBuffer,
                                frame.materialBufferCapacity,
                                capacity,
                                vk::BufferUsageFlagBits::eStorageBuffer);
}

auto FrameBuffers::writeMaterialRecords(FrameResources& frame, const panda::rendering::RenderView& view)
    -> std::expected<void, Error>
{
    _materialRecords.clear();
    _materialRecords.reserve(view.meshes.size());
    std::ranges::transform(view.meshes, std::back_inserter(_materialRecords), makeMaterialRecord);
    if (_materialRecords.empty())
    {
        return {};
    }
    return frame.materialBuffer->writeMapped(0, std::as_bytes(std::span {_materialRecords}));
}

auto FrameBuffers::writeDrawInstanceRecords(FrameResources& frame, const panda::rendering::RenderView& view)
    -> std::expected<void, Error>
{
    _meshInstanceRecords.clear();
    frame.meshInstanceOffsets.clear();
    frame.meshInstanceOffsets.reserve(view.meshes.size());
    for (std::size_t drawIndex = 0; drawIndex < view.meshes.size(); ++drawIndex)
    {
        const auto& draw = view.meshes.at(drawIndex);
        frame.meshInstanceOffsets.push_back(_meshInstanceRecords.size() * sizeof(DrawInstanceData));
        if (draw.instances.empty() || draw.material.shaderProgram.isValid())
        {
            continue;
        }
        std::ranges::transform(draw.instances, std::back_inserter(_meshInstanceRecords), [&](const auto& instance) {
            return makeDrawInstanceData(instance, draw.material, static_cast<std::uint32_t>(drawIndex));
        });
    }
    return writeDrawInstanceBuffer(frame);
}

auto FrameBuffers::writeDrawInstanceBuffer(FrameResources& frame) -> std::expected<void, Error>
{
    if (_meshInstanceRecords.empty())
    {
        return {};
    }
    if (_meshInstanceRecords.size() > std::numeric_limits<vk::DeviceSize>::max() / sizeof(DrawInstanceData))
    {
        return std::unexpected {makeError(ErrorCode::ResourceExhausted, "Mesh instances exceed Vulkan buffer limits")};
    }
    const auto requiredCapacity = _meshInstanceRecords.size() * sizeof(DrawInstanceData);
    if (auto allocated = ensureBufferCapacity(frame.meshInstanceBuffer,
                                              frame.meshInstanceBufferCapacity,
                                              requiredCapacity,
                                              vk::BufferUsageFlagBits::eVertexBuffer);
        !allocated)
    {
        return allocated;
    }
    return frame.meshInstanceBuffer->writeMapped(0, std::as_bytes(std::span {_meshInstanceRecords}));
}

auto FrameBuffers::writeLightRecords(FrameResources& frame,
                                     const panda::rendering::RenderView& view,
                                     const ShadowAtlasPlan& plan) -> std::expected<void, Error>
{
    if (view.lights.empty())
    {
        return {};
    }
    _lightRecords.clear();
    _lightRecords.reserve(view.lights.size());
    for (auto index = std::size_t {}; index < view.lights.size(); ++index)
    {
        _lightRecords.push_back(
            makeLightRecord(view.lights.at(index), plan.firstViewByLight.at(index), plan.viewCountByLight.at(index)));
    }
    return frame.lightBuffer->writeMapped(0, std::as_bytes(std::span {_lightRecords}));
}

auto FrameBuffers::writeShadowRecords(FrameResources& frame,
                                      const ShadowAtlasPlan& plan,
                                      std::optional<glm::mat4> environmentDepthViewProjection) const
    -> std::expected<void, Error>
{
    if (plan.views.empty() && !environmentDepthViewProjection)
    {
        return {};
    }
    if (!plan.views.empty())
    {
        auto records = std::vector<ShadowRecord> {};
        records.reserve(plan.views.size());
        std::ranges::transform(plan.views, std::back_inserter(records), makeShadowRecord);
        if (const auto written = frame.shadowBuffer->writeMapped(0, std::as_bytes(std::span {records})); !written)
        {
            return written;
        }
    }
    const auto matrices = makeShadowViewMatrices(plan, _shadowViewStride, environmentDepthViewProjection);
    return frame.shadowViewBuffer->writeMapped(0, matrices);
}

auto FrameBuffers::update(std::size_t index, const panda::rendering::RenderView& view, const ShadowAtlasPlan& plan)
    -> std::expected<void, Error>
{
    auto& frame = _frames.at(index);
    const auto lightCount = static_cast<std::uint32_t>(view.lights.size());
    const auto environmentDepthViewProjection =
        view.environment && view.environmentIntensity > 0.0F && view.screenSpaceOcclusionEnabled
            ? std::optional {view.camera.viewProjection}
            : std::nullopt;
    return ensureLightBuffer(frame, lightCount)
        .and_then([&] {
            return ensureShadowBuffers(frame, plan.views.size(), environmentDepthViewProjection.has_value());
        })
        .and_then([&] {
            return writeFrameUniform(frame, view, lightCount);
        })
        .and_then([&] {
            return ensureMaterialBuffer(frame, view.meshes.size());
        })
        .and_then([&] {
            return writeMaterialRecords(frame, view);
        })
        .and_then([&] {
            return writeDrawInstanceRecords(frame, view);
        })
        .and_then([&] {
            return writeLightRecords(frame, view, plan);
        })
        .and_then([&] {
            return writeShadowRecords(frame, plan, environmentDepthViewProjection);
        });
}
}
