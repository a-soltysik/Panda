// clang-format off
#include "VulkanHpp.hpp" // IWYU pragma: keep
#include <vulkan/vulkan.hpp>
// clang-format on

#include "renderer/MeshRenderer.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <glm/ext/matrix_float3x3.hpp>
#include <glm/ext/matrix_float4x4.hpp>
#include <glm/ext/vector_float3.hpp>
#include <glm/ext/vector_float4.hpp>
#include <glm/gtc/matrix_access.hpp>
#include <glm/matrix.hpp>
#include <limits>
#include <memory>
#include <optional>
#include <panda/Error.hpp>
#include <panda/diagnostics/Assert.hpp>
#include <panda/rendering/RenderView.hpp>
#include <panda/rendering/SampleCount.hpp>
#include <panda/rendering/TextureFilteringPreset.hpp>
#include <panda/resources/Mesh.hpp>
#include <ranges>
#include <utility>
#include <vector>

#include "Math.hpp"
#include "performance/PerformanceManagerImpl.hpp"
#include "renderer/FrameBindings.hpp"
#include "renderer/FrameDescriptors.hpp"
#include "renderer/MeshPipelineCache.hpp"
#include "renderer/RenderAttachments.hpp"
#include "renderer/ShaderData.hpp"
#include "resources/MeshResource.hpp"

namespace panda::core::vulkan::renderer
{
namespace
{
auto makeDrawConstants(const glm::mat4& modelMatrix, const glm::vec4& tint) -> DrawConstants
{
    const auto normalMatrix = glm::transpose(glm::inverse(glm::mat3 {modelMatrix}));
    const auto constants = DrawConstants {
        .modelMatrix = modelMatrix,
        .normalColumns = {glm::vec4 {glm::column(normalMatrix, 0), 0.0F},
                          glm::vec4 {glm::column(normalMatrix, 1), 0.0F},
                          glm::vec4 {glm::column(normalMatrix, 2), 0.0F}},
        .tint = tint
    };
    return constants;
}

auto makeDrawConstants(const panda::rendering::MeshDraw& draw) -> DrawConstants
{
    const auto& instance = draw.instances.front();
    return makeDrawConstants(instance.modelMatrix, instance.tint * draw.material.baseColor);
}

auto cameraDepthForMesh(const glm::mat4& viewProjection, const glm::mat4& modelMatrix) -> float
{
    static constexpr auto meshOrigin = glm::vec4 {0.0F, 0.0F, 0.0F, 1.0F};
    const auto clipPosition = viewProjection * modelMatrix * meshOrigin;
    if (!std::isfinite(clipPosition.z) || !std::isfinite(clipPosition.w) || clipPosition.w <= 0.0F)
    {
        return std::numeric_limits<float>::infinity();
    }
    const auto depth = clipPosition.z / clipPosition.w;
    return std::isfinite(depth) ? depth : std::numeric_limits<float>::infinity();
}
}

auto makeClearColor(vk::Format format, glm::vec3 color) -> vk::ClearColorValue
{
    const auto isSrgb = format == vk::Format::eB8G8R8A8Srgb || format == vk::Format::eR8G8B8A8Srgb;
    const auto isHdr = format == hdrColorFormat;
    return vk::ClearColorValue {
        std::array {isSrgb || isHdr ? color.x : ::panda::detail::linearToSrgb(color.x),
                    isSrgb || isHdr ? color.y : ::panda::detail::linearToSrgb(color.y),
                    isSrgb || isHdr ? color.z : ::panda::detail::linearToSrgb(color.z),
                    1.0F}
    };
}

auto makeToneMappedClearColor(vk::Format format, glm::vec3 color) -> vk::ClearColorValue
{
    const auto srgb = format == vk::Format::eB8G8R8A8Srgb || format == vk::Format::eR8G8B8A8Srgb;
    const auto transform = [srgb](float value) {
        const auto mapped =
            std::clamp((value * ((2.51F * value) + 0.03F)) / ((value * ((2.43F * value) + 0.59F)) + 0.14F), 0.0F, 1.0F);
        if (srgb)
        {
            return mapped;
        }
        return ::panda::detail::linearToSrgb(mapped);
    };
    return vk::ClearColorValue {
        std::array {transform(color.x), transform(color.y), transform(color.z), 1.0F}
    };
}

MeshRenderer::MeshRenderer(const MeshRendererCreateInfo& info)
    : _physicalDevice {info.physicalDevice},
      _device {info.device},
      _pool {info.pool},
      _performance {info.performance},
      _frameCount {info.frameCount},
      _maxLights {info.maxLights},
      _textureFilteringPreset {info.textureFilteringPreset},
      _environmentDepthRecorded(info.frameCount)
{
}

auto MeshRenderer::pipelineCache() -> MeshPipelineCache&
{
    if (_pipelineCache)
    {
        return *_pipelineCache;
    }
    panic("Mesh pipeline cache is unavailable before renderer initialization");
}

auto MeshRenderer::pipelineCache() const -> const MeshPipelineCache&
{
    if (_pipelineCache)
    {
        return *_pipelineCache;
    }
    panic("Mesh pipeline cache is unavailable before renderer initialization");
}

MeshRenderer::~MeshRenderer() = default;

auto MeshRenderer::create(const MeshRendererCreateInfo& info) -> std::expected<std::unique_ptr<MeshRenderer>, Error>
{
    if (info.frameCount == 0 || info.frameCount > std::numeric_limits<std::uint32_t>::max() || info.extent.width == 0 ||
        info.extent.height == 0 || info.colorFormat == vk::Format::eUndefined)
    {
        return std::unexpected {makeError(ErrorCode::InvalidArgument, "Invalid mesh renderer creation parameters")};
    }
    auto renderer = std::unique_ptr<MeshRenderer> {new MeshRenderer {info}};
    if (auto initialized = renderer->initialize(info); !initialized)
    {
        const auto& failure = initialized.error();
        return std::unexpected {makeError(failure.code, failure.message, failure.native, failure.source)};
    }
    return renderer;
}

auto MeshRenderer::initialize(const MeshRendererCreateInfo& info) -> std::expected<void, Error>
{
    if (_physicalDevice.getProperties().limits.maxPushConstantsSize < sizeof(DrawConstants))
    {
        return std::unexpected {
            makeError(ErrorCode::Unsupported, "Device push-constant limit is below renderer needs")};
    }
    if (const auto supported = FrameBindings::validateDeviceLimits(_physicalDevice, _maxLights); !supported)
    {
        return supported;
    }
    if (const auto attachments = initializeAttachments(info); !attachments)
    {
        return attachments;
    }
    return initializeBindingsAndPipeline();
}

auto MeshRenderer::initializeAttachments(const MeshRendererCreateInfo& info) -> std::expected<void, Error>
{
    return RenderAttachments::create({.physicalDevice = _physicalDevice,
                                      .device = _device,
                                      .pool = _pool,
                                      .extent = info.extent,
                                      .colorFormat = info.colorFormat,
                                      .frameCount = _frameCount,
                                      .requestedSampleCount = info.requestedSampleCount})
        .transform([this](std::unique_ptr<RenderAttachments> attachments) {
            _attachments = std::move(attachments);
        });
}

auto MeshRenderer::initializeBindingsAndPipeline() -> std::expected<void, Error>
{
    auto bindings = FrameBindings::create({.physicalDevice = _physicalDevice,
                                           .device = _device,
                                           .pool = _pool,
                                           .frameCount = _frameCount,
                                           .maxLights = _maxLights,
                                           .textureFilteringPreset = _textureFilteringPreset});
    if (!bindings)
    {
        return std::unexpected {bindings.error()};
    }
    _bindings = std::move(*bindings);
    _applicationBindings.emplace(_device, *_bindings, _pool, _frameCount);
    _pipelineCache.emplace(_device,
                           _bindings->getPipelineLayout(),
                           _bindings->getShaderDescriptorSchema(),
                           &*_applicationBindings);
    const auto& description = _attachments->getOutputDescription();
    pipelineCache().setOutputCompatibility({.colorFormat = description.colorFormat,
                                            .depthFormat = description.depthFormat,
                                            .sampleCount = description.sampleCount});
    return {};
}

auto MeshRenderer::resize(vk::Extent2D extent,
                          vk::Format colorFormat,
                          panda::rendering::SampleCount requestedSampleCount) -> std::expected<void, Error>
{
    auto pending = _attachments->prepareResize(extent, colorFormat, requestedSampleCount);
    if (!pending)
    {
        return std::unexpected {pending.error()};
    }
    const auto& description = pending->description;
    pipelineCache().setOutputCompatibility({.colorFormat = description.colorFormat,
                                            .depthFormat = description.depthFormat,
                                            .sampleCount = description.sampleCount});
    _attachments->publishResize(std::move(*pending));
    std::ranges::fill(_environmentDepthRecorded, std::uint8_t {});
    return {};
}

auto MeshRenderer::updateFrame(std::size_t frameIndex, const panda::rendering::RenderView& view)
    -> std::expected<void, Error>
{
    if (const auto updated = updateFrameBindings(frameIndex, view); !updated)
    {
        return updated;
    }
    if (const auto prepared =
            panda::expect(_applicationBindings, "Custom shader bindings are unavailable").prepare(frameIndex, view);
        !prepared)
    {
        return prepared;
    }
    return pipelineCache().prepare(view);
}

auto MeshRenderer::updateFrameBindings(std::size_t frameIndex, const panda::rendering::RenderView& view)
    -> std::expected<void, Error>
{
    auto frameViews = FrameViews {.shadowArray = _attachments->getShadowView(frameIndex),
                                  .textureFallback = _attachments->getShadowLayerView(frameIndex, 0),
                                  .environmentDepth = _attachments->getEnvironmentDepthView(frameIndex)};
    if (const auto updated = _bindings->updateFrameWithViews(frameIndex, view, frameViews); !updated)
    {
        return updated;
    }
    const auto shadowLayerCount = _bindings->getShadowAtlasPlan(frameIndex).atlasLayerCount;
    auto atlasGrown = _attachments->ensureShadowAtlasLayers(frameIndex, shadowLayerCount);
    if (!atlasGrown)
    {
        return std::unexpected {std::move(atlasGrown.error())};
    }
    if (*atlasGrown)
    {
        frameViews = FrameViews {.shadowArray = _attachments->getShadowView(frameIndex),
                                 .textureFallback = _attachments->getShadowLayerView(frameIndex, 0),
                                 .environmentDepth = _attachments->getEnvironmentDepthView(frameIndex)};
        if (const auto updated = _bindings->updateFrameWithViews(frameIndex, view, frameViews); !updated)
        {
            return updated;
        }
    }
    return {};
}

auto MeshRenderer::getSampleCount() const noexcept -> vk::SampleCountFlagBits
{
    return getOutputDescription().sampleCount;
}

auto MeshRenderer::getEffectiveAnisotropy(panda::rendering::TextureFilteringPreset preset) const noexcept -> float
{
    return _bindings->getEffectiveAnisotropy(preset);
}

auto MeshRenderer::getOutputDescription() const noexcept -> const OutputDescription&
{
    return _attachments->getOutputDescription();
}

auto MeshRenderer::getResolvedColorView(std::size_t frameIndex) const -> vk::ImageView
{
    return _attachments->getResolvedColorView(frameIndex);
}

void MeshRenderer::record(vk::CommandBuffer command,
                          std::size_t frameIndex,
                          const panda::rendering::RenderView& view,
                          std::size_t performanceSlot)
{
    _environmentDepthRecorded.at(frameIndex) = 0;
    recordShadowPass(command, frameIndex, view);
    if (_performance != nullptr)
    {
        _performance->recordShadowEnd(performanceSlot, command);
    }
    if (view.environment && view.environmentIntensity > 0.0F && view.screenSpaceOcclusionEnabled)
    {
        _attachments->transitionEnvironmentDepthForAttachment(command, frameIndex);
        recordEnvironmentDepthPass(command, frameIndex, view);
        _attachments->transitionEnvironmentDepthForSampling(command, frameIndex);
        _environmentDepthRecorded.at(frameIndex) = 1;
    }
    _attachments->transitionColor(command, frameIndex);
    _attachments->transitionDepth(command, frameIndex);
    _attachments->transitionResolvedColorToAttachment(command, frameIndex);
    recordAttachments(command, _attachments->getResolvedColorView(frameIndex), frameIndex, view.backgroundColor);
    recordColorPass(command, frameIndex, view);
    _attachments->transitionResolvedColorToSampling(command, frameIndex);
}

void MeshRenderer::recordShadowPass(vk::CommandBuffer command,
                                    std::size_t frameIndex,
                                    const panda::rendering::RenderView& view)
{
    _attachments->transitionShadowForAttachment(command, frameIndex);
    const auto& plan = _bindings->getShadowAtlasPlan(frameIndex);
    for (auto layer = std::uint32_t {}; layer < plan.atlasLayerCount; ++layer)
    {
        recordShadowLayer(command, frameIndex, view, layer);
    }
    _attachments->transitionShadowForSampling(command, frameIndex);
}

void MeshRenderer::recordEnvironmentDepthPass(vk::CommandBuffer command,
                                              std::size_t frameIndex,
                                              const panda::rendering::RenderView& view)
{
    const auto& output = _attachments->getOutputDescription();
    setViewportAndScissor(command, output.extent);
    bindFrameDescriptorSet(
        command,
        {.frameIndex = frameIndex, .shadowViewOffset = _bindings->getEnvironmentDepthViewOffset(frameIndex)});
    recordDepthAttachment(command, _attachments->getEnvironmentDepthView(frameIndex), output.extent);
    auto materialIndex = std::uint32_t {};
    for (const auto& draw : view.meshes)
    {
        if (!draw.instances.empty() && draw.depthTest &&
            draw.material.alphaMode != panda::rendering::AlphaMode::Blend &&
            (!draw.material.shaderProgram.isValid() || pipelineCache().hasShadowPipeline(draw)))
        {
            recordDraw(command,
                       frameIndex,
                       draw,
                       {.shadowPass = true, .materialIndex = materialIndex, .drawIndex = materialIndex});
        }
        ++materialIndex;
    }
    for (const auto& [index, draw] : std::views::enumerate(view.proceduralDraws))
    {
        if (draw.vertexCount != 0 && draw.instanceCount != 0 && pipelineCache().hasShadowPipeline(draw))
        {
            recordProceduralShadowDraw(command, frameIndex, draw, view.meshes.size() + static_cast<std::size_t>(index));
        }
    }
    command.endRendering();
}

void MeshRenderer::recordShadowLayer(vk::CommandBuffer command,
                                     std::size_t frameIndex,
                                     const panda::rendering::RenderView& view,
                                     std::uint32_t layer)
{
    recordDepthAttachment(command, _attachments->getShadowLayerView(frameIndex, layer), shadowExtent);
    const auto& plan = _bindings->getShadowAtlasPlan(frameIndex);
    for (auto shadowViewIndex = std::size_t {}; shadowViewIndex < plan.views.size(); ++shadowViewIndex)
    {
        if (plan.views.at(shadowViewIndex).tile.layer == layer)
        {
            recordShadowView(command, frameIndex, view, shadowViewIndex);
        }
    }
    command.endRendering();
}

void MeshRenderer::recordShadowView(vk::CommandBuffer command,
                                    std::size_t frameIndex,
                                    const panda::rendering::RenderView& view,
                                    std::size_t shadowViewIndex)
{
    const auto& shadowView = _bindings->getShadowAtlasPlan(frameIndex).views.at(shadowViewIndex);
    setViewportAndScissor(
        command,
        {.width = shadowView.tile.resolution, .height = shadowView.tile.resolution},
        {.x = static_cast<std::int32_t>(shadowView.tile.x), .y = static_cast<std::int32_t>(shadowView.tile.y)});
    bindFrameDescriptorSet(
        command,
        {.frameIndex = frameIndex,
         .shadowViewOffset = _bindings->getShadowViewOffset(frameIndex, static_cast<std::uint32_t>(shadowViewIndex))});
    auto materialIndex = std::uint32_t {};
    for (const auto& draw : view.meshes)
    {
        if (!draw.instances.empty() && draw.material.alphaMode != panda::rendering::AlphaMode::Blend)
        {
            recordDraw(command,
                       frameIndex,
                       draw,
                       {.shadowPass = true, .materialIndex = materialIndex, .drawIndex = materialIndex});
        }
        ++materialIndex;
    }
    for (const auto& [index, draw] : std::views::enumerate(view.proceduralDraws))
    {
        if (draw.vertexCount != 0 && draw.instanceCount != 0)
        {
            recordProceduralShadowDraw(command, frameIndex, draw, view.meshes.size() + static_cast<std::size_t>(index));
        }
    }
}

void MeshRenderer::recordColorPass(vk::CommandBuffer command,
                                   std::size_t frameIndex,
                                   const panda::rendering::RenderView& view)
{
    setViewportAndScissor(command, _attachments->getOutputDescription().extent);
    bindFrameDescriptorSet(command, {.frameIndex = frameIndex, .shadowViewOffset = 0});
    if (view.skybox)
    {
        command.bindPipeline(vk::PipelineBindPoint::eGraphics, pipelineCache().getSkyboxPipeline());
        command.draw(3, 1, 0, 0);
    }
    recordMeshColorDraws(command, frameIndex, view);
    recordProceduralColorDraws(command, frameIndex, view);
    recordBlendedDraws(command, frameIndex, view.environment.has_value());
    command.endRendering();
}

void MeshRenderer::recordMeshColorDraws(vk::CommandBuffer command,
                                        std::size_t frameIndex,
                                        const panda::rendering::RenderView& view)
{
    auto materialIndex = std::uint32_t {};
    for (const auto& draw : view.meshes)
    {
        if (draw.instances.empty())
        {
            ++materialIndex;
            continue;
        }
        if (draw.material.alphaMode == panda::rendering::AlphaMode::Blend)
        {
            // shortcut: sort by mesh origin; intersecting meshes need finer sorting.
            _blendDraws.push_back(
                {.draw = &draw,
                 .materialIndex = materialIndex,
                 .cameraDepth = cameraDepthForMesh(view.camera.viewProjection, draw.instances.front().modelMatrix),
                 .drawIndex = materialIndex});
        }
        else
        {
            recordDraw(command,
                       frameIndex,
                       draw,
                       {.shadowPass = false,
                        .materialIndex = materialIndex,
                        .hasEnvironment = view.environment.has_value(),
                        .drawIndex = materialIndex});
        }
        ++materialIndex;
    }
}

void MeshRenderer::recordProceduralColorDraws(vk::CommandBuffer command,
                                              std::size_t frameIndex,
                                              const panda::rendering::RenderView& view)
{
    for (const auto& [index, draw] : std::views::enumerate(view.proceduralDraws))
    {
        if (draw.vertexCount != 0 && draw.instanceCount != 0)
        {
            recordProceduralDraw(command, frameIndex, draw, view.meshes.size() + static_cast<std::size_t>(index));
        }
    }
}

void MeshRenderer::recordBlendedDraws(vk::CommandBuffer command, std::size_t frameIndex, bool hasEnvironment)
{
    std::ranges::stable_sort(_blendDraws, [](const BlendDraw& left, const BlendDraw& right) {
        return left.cameraDepth > right.cameraDepth;
    });
    for (const auto& blendDraw : _blendDraws)
    {
        recordDraw(command,
                   frameIndex,
                   *blendDraw.draw,
                   {.materialIndex = blendDraw.materialIndex,
                    .hasEnvironment = hasEnvironment,
                    .drawIndex = blendDraw.drawIndex});
    }
    _blendDraws.clear();
}

void MeshRenderer::recordAttachments(vk::CommandBuffer command,
                                     vk::ImageView outputView,
                                     std::size_t frameIndex,
                                     glm::vec3 backgroundColor) const
{
    const auto& output = _attachments->getOutputDescription();
    const auto multisampled = output.sampleCount != vk::SampleCountFlagBits::e1;
    auto color = vk::RenderingAttachmentInfo {
        .imageView = multisampled ? _attachments->getColorView(frameIndex) : outputView,
        .imageLayout = vk::ImageLayout::eColorAttachmentOptimal,
        .loadOp = vk::AttachmentLoadOp::eClear,
        .storeOp = multisampled ? vk::AttachmentStoreOp::eDontCare : vk::AttachmentStoreOp::eStore,
        .clearValue = vk::ClearValue {.color = makeClearColor(output.colorFormat, backgroundColor)}};
    if (multisampled)
    {
        color.resolveMode = vk::ResolveModeFlagBits::eAverage;
        color.resolveImageView = outputView;
        color.resolveImageLayout = vk::ImageLayout::eColorAttachmentOptimal;
    }
    const auto depth = vk::RenderingAttachmentInfo {
        .imageView = _attachments->getDepthView(frameIndex),
        .imageLayout = vk::ImageLayout::eDepthAttachmentOptimal,
        .loadOp = vk::AttachmentLoadOp::eClear,
        .storeOp = vk::AttachmentStoreOp::eDontCare,
        .clearValue = vk::ClearValue {.depthStencil = vk::ClearDepthStencilValue {.depth = 1.0F, .stencil = 0}}};
    const auto info = vk::RenderingInfo {.renderArea = vk::Rect2D {.extent = output.extent},
                                         .layerCount = 1,
                                         .colorAttachmentCount = 1,
                                         .pColorAttachments = &color,
                                         .pDepthAttachment = &depth};
    command.beginRendering(info);
}

void MeshRenderer::recordDepthAttachment(vk::CommandBuffer command, vk::ImageView depthView, vk::Extent2D extent)
{
    const auto depth = vk::RenderingAttachmentInfo {
        .imageView = depthView,
        .imageLayout = vk::ImageLayout::eDepthAttachmentOptimal,
        .loadOp = vk::AttachmentLoadOp::eClear,
        .storeOp = vk::AttachmentStoreOp::eStore,
        .clearValue = vk::ClearValue {.depthStencil = vk::ClearDepthStencilValue {.depth = 1.0F, .stencil = 0}}};
    const auto info =
        vk::RenderingInfo {.renderArea = vk::Rect2D {.extent = extent}, .layerCount = 1, .pDepthAttachment = &depth};
    command.beginRendering(info);
}

void MeshRenderer::setViewportAndScissor(vk::CommandBuffer command, vk::Extent2D extent, vk::Offset2D offset)
{
    command.setViewport(0,
                        vk::Viewport {.x = static_cast<float>(offset.x),
                                      .y = static_cast<float>(offset.y),
                                      .width = static_cast<float>(extent.width),
                                      .height = static_cast<float>(extent.height),
                                      .minDepth = 0.0F,
                                      .maxDepth = 1.0F});
    command.setScissor(0, vk::Rect2D {.offset = offset, .extent = extent});
}

void MeshRenderer::bindFrameDescriptorSet(vk::CommandBuffer command, FrameDescriptorBinding binding) const
{
    const auto descriptorSet = _bindings->getFrameDescriptorSet(binding.frameIndex);
    command.bindDescriptorSets(vk::PipelineBindPoint::eGraphics,
                               _bindings->getPipelineLayout(),
                               _bindings->getFrameDescriptorSetIndex(),
                               1,
                               &descriptorSet,
                               1,
                               &binding.shadowViewOffset);
}

void MeshRenderer::recordDraw(vk::CommandBuffer command,
                              std::size_t frameIndex,
                              const panda::rendering::MeshDraw& draw,
                              const DrawPass& pass) const
{
    const auto pipeline = pass.shadowPass ? pipelineCache().getShadowPipeline(draw)
                                          : pipelineCache().getPipeline(draw, pass.hasEnvironment);
    command.bindPipeline(vk::PipelineBindPoint::eGraphics, pipeline);
    bindTextureDescriptors(command, frameIndex, draw, pass);
    bindApplicationDrawResources(command, frameIndex, draw, pass);
    if (draw.material.shaderProgram.isValid())
    {
        recordCustomShaderMeshDraw(command, draw, pass);
        return;
    }
    recordInstancedMeshDraw(command, frameIndex, draw, pass);
}

void MeshRenderer::recordCustomShaderMeshDraw(vk::CommandBuffer command,
                                              const panda::rendering::MeshDraw& draw,
                                              const DrawPass& pass) const
{
    const auto& mesh = *::panda::detail::MeshResource::getResource(draw.mesh);
    const auto vertexBuffer = mesh.getVertexBuffer()->getNative();
    static constexpr auto vertexOffset = vk::DeviceSize {};
    const auto constants = makeDrawConstants(draw);
    command.pushConstants(_bindings->getPipelineLayout(),
                          vk::ShaderStageFlagBits::eVertex,
                          0,
                          sizeof(constants),
                          &constants);
    command.bindVertexBuffers(0, 1, &vertexBuffer, &vertexOffset);
    recordMeshDraw(command, mesh, 1, pass.materialIndex);
}

void MeshRenderer::recordInstancedMeshDraw(vk::CommandBuffer command,
                                           std::size_t frameIndex,
                                           const panda::rendering::MeshDraw& draw,
                                           const DrawPass& pass) const
{
    const auto& mesh = *::panda::detail::MeshResource::getResource(draw.mesh);
    const auto vertexBuffer = mesh.getVertexBuffer()->getNative();
    static constexpr auto vertexOffset = vk::DeviceSize {};
    const auto instanceBuffer = _bindings->getDrawInstanceBuffer(frameIndex);
    const auto buffers = std::array {vertexBuffer, instanceBuffer};
    const auto offsets = std::array {vertexOffset, _bindings->getDrawInstanceOffset(frameIndex, pass.drawIndex)};
    command.bindVertexBuffers(0, static_cast<std::uint32_t>(buffers.size()), buffers.data(), offsets.data());
    recordMeshDraw(command, mesh, static_cast<std::uint32_t>(draw.instances.size()), 0);
}

void MeshRenderer::bindApplicationDrawResources(vk::CommandBuffer command,
                                                std::size_t frameIndex,
                                                const panda::rendering::MeshDraw& draw,
                                                const DrawPass& pass) const
{
    if (draw.material.shaderProgram.isValid())
    {
        const auto& bindings = panda::expect(_applicationBindings, "Custom shader bindings are unavailable");
        if (pass.shadowPass)
        {
            bindings.bindForShadow(command,
                                   {.frameIndex = frameIndex, .drawIndex = pass.materialIndex},
                                   draw.material.shaderProgram);
        }
        else
        {
            bindings.bind(command, {.frameIndex = frameIndex, .drawIndex = pass.materialIndex});
        }
    }
}

void MeshRenderer::recordProceduralDraw(vk::CommandBuffer command,
                                        std::size_t frameIndex,
                                        const panda::rendering::ProceduralDraw& draw,
                                        std::size_t applicationDrawIndex) const
{
    command.bindPipeline(vk::PipelineBindPoint::eGraphics, pipelineCache().getPipeline(draw));
    panda::expect(_applicationBindings, "Custom shader bindings are unavailable")
        .bind(command, {.frameIndex = frameIndex, .drawIndex = applicationDrawIndex});
    const auto constants = makeDrawConstants(draw.modelMatrix, draw.tint);
    command.pushConstants(_bindings->getPipelineLayout(),
                          vk::ShaderStageFlagBits::eVertex,
                          0,
                          sizeof(constants),
                          &constants);
    command.draw(draw.vertexCount, draw.instanceCount, 0, 0);
}

void MeshRenderer::recordProceduralShadowDraw(vk::CommandBuffer command,
                                              std::size_t frameIndex,
                                              const panda::rendering::ProceduralDraw& draw,
                                              std::size_t applicationDrawIndex) const
{
    command.bindPipeline(vk::PipelineBindPoint::eGraphics, pipelineCache().getShadowPipeline(draw));
    panda::expect(_applicationBindings, "Custom shader bindings are unavailable")
        .bindForShadow(command, {.frameIndex = frameIndex, .drawIndex = applicationDrawIndex}, draw.shaderProgram);
    const auto constants = makeDrawConstants(draw.modelMatrix, draw.tint);
    command.pushConstants(_bindings->getPipelineLayout(),
                          vk::ShaderStageFlagBits::eVertex,
                          0,
                          sizeof(constants),
                          &constants);
    command.draw(draw.vertexCount, draw.instanceCount, 0, 0);
}

void MeshRenderer::bindTextureDescriptors(vk::CommandBuffer command,
                                          std::size_t frameIndex,
                                          const panda::rendering::MeshDraw& draw,
                                          const DrawPass& pass) const
{
    if (!pass.shadowPass ||
        (draw.material.alphaMode == panda::rendering::AlphaMode::Mask && draw.material.baseColorTexture.isValid()))
    {
        const auto textureSet = _bindings->getTextureDescriptorSet(frameIndex, pass.materialIndex);
        command.bindDescriptorSets(vk::PipelineBindPoint::eGraphics,
                                   _bindings->getPipelineLayout(),
                                   _bindings->getTextureDescriptorSetIndex(),
                                   1,
                                   &textureSet,
                                   0,
                                   nullptr);
    }
}

void MeshRenderer::recordMeshDraw(vk::CommandBuffer command,
                                  const ::panda::detail::MeshResource& mesh,
                                  std::uint32_t instanceCount,
                                  std::uint32_t firstInstance)
{
    const auto& indices = mesh.getLayout().getIndices();
    if (indices)
    {
        const auto nativeType =
            indices->type == panda::resources::MeshIndexType::UInt16 ? vk::IndexType::eUint16 : vk::IndexType::eUint32;
        command.bindIndexBuffer(mesh.getIndexBuffer()->getNative(), 0, nativeType);
        command.drawIndexed(indices->count, instanceCount, 0, 0, firstInstance);
        return;
    }
    command.draw(mesh.getLayout().getVertexCount(), instanceCount, 0, firstInstance);
}

void MeshRenderer::markSubmitted(std::size_t frameIndex) noexcept
{
    _attachments->markSubmitted(frameIndex, _environmentDepthRecorded.at(frameIndex) != 0);
    _environmentDepthRecorded.at(frameIndex) = 0;
}
}
