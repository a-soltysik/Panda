// clang-format off
#include <panda/Error.hpp>
#include "VulkanHpp.hpp" // IWYU pragma: keep
#include <vulkan/vulkan.hpp>
// clang-format on

#include "renderer/RenderAttachments.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <limits>
#include <memory>
#include <panda/rendering/SampleCount.hpp>
#include <panda/vulkan/Error.hpp>
#include <ranges>
#include <utility>
#include <vector>

#include "FrameResultMapping.hpp"
#include "resources/TextureResource.hpp"
#include "resources/memory/MemoryPool.hpp"

namespace panda::core::vulkan::renderer
{
namespace
{
using TextureAttachments = std::vector<std::shared_ptr<::panda::detail::TextureResource>>;

template <typename Factory>
auto createAttachmentsIf(bool required, Factory&& factory) -> std::expected<TextureAttachments, Error>
{
    if (required)
    {
        return std::forward<Factory>(factory)();
    }
    return TextureAttachments {};
}

auto depthFormatSupported(vk::PhysicalDevice physicalDevice, vk::Format format) -> std::expected<bool, Error>
{
    constexpr auto usage = vk::ImageUsageFlagBits::eDepthStencilAttachment | vk::ImageUsageFlagBits::eSampled;
    const auto support =
        physicalDevice.getImageFormatProperties(format, vk::ImageType::e2D, vk::ImageTiling::eOptimal, usage, {});
    if (support.result == vk::Result::eErrorFormatNotSupported)
    {
        return false;
    }
    if (support.result != vk::Result::eSuccess)
    {
        return std::unexpected {panda::vulkan::makeVulkanError(support.result)};
    }
    return (support.value.sampleCounts & vk::SampleCountFlagBits::e1) != vk::SampleCountFlags {} &&
           support.value.maxExtent.width >= shadowExtent.width && support.value.maxExtent.height >= shadowExtent.height;
}

auto hdrImageUsageSupported(vk::PhysicalDevice physicalDevice) -> Result<void>
{
    constexpr auto usage = vk::ImageUsageFlagBits::eColorAttachment | vk::ImageUsageFlagBits::eSampled;
    const auto support = physicalDevice.getImageFormatProperties(hdrColorFormat,
                                                                 vk::ImageType::e2D,
                                                                 vk::ImageTiling::eOptimal,
                                                                 usage,
                                                                 {});
    if (support.result == vk::Result::eErrorFormatNotSupported ||
        (support.result == vk::Result::eSuccess && !(support.value.sampleCounts & vk::SampleCountFlagBits::e1)))
    {
        return std::unexpected {makeError(ErrorCode::Unsupported, "HDR color format cannot be used for rendering")};
    }
    if (support.result != vk::Result::eSuccess)
    {
        return std::unexpected {panda::vulkan::makeVulkanError(support.result)};
    }
    return {};
}

auto hdrFormatSupported(vk::PhysicalDevice physicalDevice) -> Result<void>
{
    const auto features = physicalDevice.getFormatProperties(hdrColorFormat).optimalTilingFeatures;
    if (!(features & vk::FormatFeatureFlagBits::eColorAttachment) ||
        !(features & vk::FormatFeatureFlagBits::eColorAttachmentBlend) ||
        !(features & vk::FormatFeatureFlagBits::eSampledImage))
    {
        return std::unexpected {
            makeError(ErrorCode::Unsupported, "HDR color format lacks attachment, blend or sampling support")};
    }
    return hdrImageUsageSupported(physicalDevice);
}

auto querySampleCounts(vk::PhysicalDevice physicalDevice,
                       vk::Format format,
                       vk::ImageUsageFlags usage,
                       const char* unsupportedMessage) -> std::expected<vk::SampleCountFlags, Error>
{
    const auto support =
        physicalDevice.getImageFormatProperties(format, vk::ImageType::e2D, vk::ImageTiling::eOptimal, usage, {});
    if (support.result == vk::Result::eErrorFormatNotSupported)
    {
        return std::unexpected {makeError(ErrorCode::Unsupported, unsupportedMessage)};
    }
    if (support.result != vk::Result::eSuccess)
    {
        return std::unexpected {panda::vulkan::makeVulkanError(support.result)};
    }
    return support.value.sampleCounts;
}

auto depthAttachmentsChanged(const OutputDescription& current, const OutputDescription& next) -> bool
{
    return current.extent.width != next.extent.width || current.extent.height != next.extent.height ||
           current.depthFormat != next.depthFormat || current.sampleCount != next.sampleCount;
}

auto environmentDepthAttachmentsChanged(const OutputDescription& current, const OutputDescription& next) -> bool
{
    return current.extent.width != next.extent.width || current.extent.height != next.extent.height ||
           current.depthFormat != next.depthFormat;
}

auto colorAttachmentsChanged(const OutputDescription& current, const OutputDescription& next) -> bool
{
    return current.extent.width != next.extent.width || current.extent.height != next.extent.height ||
           current.colorFormat != next.colorFormat || current.sampleCount != next.sampleCount;
}

auto resolvedColorAttachmentsChanged(const OutputDescription& current, const OutputDescription& next) -> bool
{
    return current.extent.width != next.extent.width || current.extent.height != next.extent.height ||
           current.colorFormat != next.colorFormat;
}
}

RenderAttachments::RenderAttachments(vk::PhysicalDevice physicalDevice,
                                     const vk::raii::Device& device,
                                     resources::MemoryPool& pool,
                                     std::size_t frameCount)
    : _physicalDevice {physicalDevice},
      _device {device},
      _pool {pool},
      _frames(frameCount)
{
}

RenderAttachments::~RenderAttachments() = default;

namespace
{
auto chooseDepthFormat(vk::PhysicalDevice physicalDevice) -> Result<vk::Format>;
}

auto RenderAttachments::create(const RenderAttachmentsCreateInfo& info)
    -> std::expected<std::unique_ptr<RenderAttachments>, Error>
{
    if (info.frameCount == 0 || info.frameCount > std::numeric_limits<std::uint32_t>::max() || info.extent.width == 0 ||
        info.extent.height == 0 || info.colorFormat == vk::Format::eUndefined)
    {
        return std::unexpected {makeError(ErrorCode::InvalidArgument, "Invalid render attachment creation parameters")};
    }
    if (const auto supported = hdrFormatSupported(info.physicalDevice); !supported)
    {
        return std::unexpected {supported.error()};
    }
    auto attachments = std::unique_ptr<RenderAttachments> {
        new RenderAttachments {info.physicalDevice, info.device, info.pool, info.frameCount}
    };
    if (const auto initialized = attachments->initialize(info); !initialized)
    {
        return std::unexpected {initialized.error()};
    }
    return attachments;
}

auto RenderAttachments::initialize(const RenderAttachmentsCreateInfo& info) -> std::expected<void, Error>
{
    const auto depthFormat = chooseDepthFormat(_physicalDevice);
    if (!depthFormat)
    {
        return std::unexpected {depthFormat.error()};
    }
    _description.depthFormat = *depthFormat;
    if (const auto shadows = initializeShadowMaps(); !shadows)
    {
        return shadows;
    }
    auto resize = prepareResize(info.extent, info.colorFormat, info.requestedSampleCount);
    if (!resize)
    {
        return std::unexpected {resize.error()};
    }
    publishResize(std::move(*resize));
    return {};
}

auto RenderAttachments::initializeShadowMaps() -> std::expected<void, Error>
{
    auto maps = createShadowMaps(1);
    if (!maps)
    {
        return std::unexpected {maps.error()};
    }
    for (auto index = std::size_t {}; index < _frames.size(); ++index)
    {
        _frames.at(index).shadowMap = std::move(maps->at(index));
    }
    return {};
}

auto RenderAttachments::createDepthAttachments(vk::Extent2D extent, vk::SampleCountFlagBits samples)
    -> std::expected<std::vector<std::shared_ptr<::panda::detail::TextureResource>>, Error>
{
    auto attachments = std::vector<std::shared_ptr<::panda::detail::TextureResource>> {};
    attachments.reserve(_frames.size());
    for (auto index = std::size_t {}; index < _frames.size(); ++index)
    {
        auto attachment =
            ::panda::detail::TextureResource::createNative(_device,
                                                           _pool,
                                                           {.extent = extent,
                                                            .format = _description.depthFormat,
                                                            .usage = vk::ImageUsageFlagBits::eDepthStencilAttachment},
                                                           samples);
        if (!attachment)
        {
            return std::unexpected {attachment.error()};
        }
        attachments.push_back(std::move(*attachment));
    }
    return attachments;
}

auto RenderAttachments::createEnvironmentDepthAttachments(vk::Extent2D extent)
    -> std::expected<std::vector<std::shared_ptr<::panda::detail::TextureResource>>, Error>
{
    auto attachments = std::vector<std::shared_ptr<::panda::detail::TextureResource>> {};
    attachments.reserve(_frames.size());
    for (auto index = std::size_t {}; index < _frames.size(); ++index)
    {
        auto attachment = ::panda::detail::TextureResource::createNative(
            _device,
            _pool,
            {.extent = extent,
             .format = _description.depthFormat,
             .usage = vk::ImageUsageFlagBits::eDepthStencilAttachment | vk::ImageUsageFlagBits::eSampled});
        if (!attachment)
        {
            return std::unexpected {attachment.error()};
        }
        attachments.push_back(std::move(*attachment));
    }
    return attachments;
}

auto RenderAttachments::createColorAttachments(vk::Extent2D extent, vk::Format format, vk::SampleCountFlagBits samples)
    -> std::expected<std::vector<std::shared_ptr<::panda::detail::TextureResource>>, Error>
{
    auto attachments = std::vector<std::shared_ptr<::panda::detail::TextureResource>> {};
    if (samples == vk::SampleCountFlagBits::e1)
    {
        return attachments;
    }
    attachments.reserve(_frames.size());
    for (auto index = std::size_t {}; index < _frames.size(); ++index)
    {
        auto attachment = ::panda::detail::TextureResource::createNative(
            _device,
            _pool,
            {.extent = extent, .format = format, .usage = vk::ImageUsageFlagBits::eColorAttachment},
            samples);
        if (!attachment)
        {
            return std::unexpected {attachment.error()};
        }
        attachments.push_back(std::move(*attachment));
    }
    return attachments;
}

auto RenderAttachments::createResolvedColorAttachments(vk::Extent2D extent)
    -> std::expected<std::vector<std::shared_ptr<::panda::detail::TextureResource>>, Error>
{
    auto attachments = std::vector<std::shared_ptr<::panda::detail::TextureResource>> {};
    attachments.reserve(_frames.size());
    for (auto index = std::size_t {}; index < _frames.size(); ++index)
    {
        auto attachment = ::panda::detail::TextureResource::createNative(
            _device,
            _pool,
            {.extent = extent,
             .format = hdrColorFormat,
             .usage = vk::ImageUsageFlagBits::eColorAttachment | vk::ImageUsageFlagBits::eSampled});
        if (!attachment)
        {
            return std::unexpected {attachment.error()};
        }
        attachments.push_back(std::move(*attachment));
    }
    return attachments;
}

auto RenderAttachments::createShadowMaps(std::uint32_t layerCount)
    -> std::expected<std::vector<std::shared_ptr<::panda::detail::TextureResource>>, Error>
{
    auto maps = std::vector<std::shared_ptr<::panda::detail::TextureResource>> {};
    maps.reserve(_frames.size());
    for (auto index = std::size_t {}; index < _frames.size(); ++index)
    {
        auto map = ::panda::detail::TextureResource::createNative(
            _device,
            _pool,
            {.extent = shadowExtent,
             .format = _description.depthFormat,
             .usage = vk::ImageUsageFlagBits::eDepthStencilAttachment | vk::ImageUsageFlagBits::eSampled,
             .arrayLayers = layerCount,
             .createArrayView = true});
        if (!map)
        {
            return std::unexpected {map.error()};
        }
        maps.push_back(std::move(*map));
    }
    return maps;
}

namespace
{
constexpr auto sampleCountChoices =
    std::array {vk::SampleCountFlagBits::e4, vk::SampleCountFlagBits::e2, vk::SampleCountFlagBits::e1};

auto chooseDepthFormat(vk::PhysicalDevice physicalDevice) -> Result<vk::Format>
{
    for (const auto format : {vk::Format::eD32Sfloat, vk::Format::eD16Unorm})
    {
        const auto supported = depthFormatSupported(physicalDevice, format);
        if (!supported)
        {
            return std::unexpected {supported.error()};
        }
        if (*supported)
        {
            return format;
        }
    }
    return std::unexpected {makeError(ErrorCode::Unsupported, "Device has no supported depth attachment format")};
}

auto supportedSampleCounts(vk::PhysicalDevice physicalDevice, vk::Format colorFormat, vk::Format depthFormat)
    -> Result<vk::SampleCountFlags>
{
    const auto colorSamples = querySampleCounts(physicalDevice,
                                                colorFormat,
                                                vk::ImageUsageFlagBits::eColorAttachment,
                                                "Output format cannot be used as a color attachment");
    if (!colorSamples)
    {
        return std::unexpected {colorSamples.error()};
    }
    const auto depthSamples = querySampleCounts(physicalDevice,
                                                depthFormat,
                                                vk::ImageUsageFlagBits::eDepthStencilAttachment,
                                                "Depth format cannot be used as a depth attachment");
    if (!depthSamples)
    {
        return std::unexpected {depthSamples.error()};
    }
    const auto limits = physicalDevice.getProperties().limits;
    const auto framebufferSamples = limits.framebufferColorSampleCounts & limits.framebufferDepthSampleCounts;
    return *colorSamples & *depthSamples & framebufferSamples;
}

auto chooseSampleCount(vk::SampleCountFlags supportedSamples, panda::rendering::SampleCount requested)
    -> Result<vk::SampleCountFlagBits>
{
    auto available = sampleCountChoices | std::views::filter([&](vk::SampleCountFlagBits candidate) {
                         return mapSampleCount(candidate) <= requested && (supportedSamples & candidate);
                     });
    if (!available.empty())
    {
        return available.front();
    }
    return std::unexpected {makeError(ErrorCode::Unsupported, "No common color and depth sample count is supported")};
}
}

auto RenderAttachments::getSupportedSampleCounts(vk::PhysicalDevice physicalDevice, vk::Format colorFormat)
    -> Result<std::vector<panda::rendering::SampleCount>>
{
    const auto depthFormat = chooseDepthFormat(physicalDevice);
    if (!depthFormat)
    {
        return std::unexpected {depthFormat.error()};
    }
    const auto supported = supportedSampleCounts(physicalDevice, colorFormat, *depthFormat);
    if (!supported)
    {
        return std::unexpected {supported.error()};
    }
    auto counts = std::vector<panda::rendering::SampleCount> {};
    for (const auto samples : sampleCountChoices)
    {
        if (*supported & samples)
        {
            counts.push_back(mapSampleCount(samples));
        }
    }
    return counts;
}

auto RenderAttachments::validateRequiredFormats(vk::PhysicalDevice physicalDevice) -> Result<void>
{
    if (const auto supported = hdrFormatSupported(physicalDevice); !supported)
    {
        return supported;
    }
    const auto depthFormat = chooseDepthFormat(physicalDevice);
    if (!depthFormat)
    {
        return std::unexpected {depthFormat.error()};
    }
    return {};
}

auto RenderAttachments::getOutputDescription() const noexcept -> const OutputDescription&
{
    return _description;
}

auto RenderAttachments::getShadowView(std::size_t frameIndex) const -> vk::ImageView
{
    return _frames.at(frameIndex).shadowMap->getNativeArrayView();
}

auto RenderAttachments::getShadowLayerView(std::size_t frameIndex, std::uint32_t layer) const -> vk::ImageView
{
    return _frames.at(frameIndex).shadowMap->getLayerView(layer);
}

auto RenderAttachments::getDepthView(std::size_t frameIndex) const -> vk::ImageView
{
    return _frames.at(frameIndex).depthAttachment->getNativeView();
}

auto RenderAttachments::getEnvironmentDepthView(std::size_t frameIndex) const -> vk::ImageView
{
    return _frames.at(frameIndex).environmentDepthAttachment->getNativeView();
}

auto RenderAttachments::getColorView(std::size_t frameIndex) const -> vk::ImageView
{
    const auto& attachment = _frames.at(frameIndex).colorAttachment;
    return attachment ? attachment->getNativeView() : vk::ImageView {};
}

auto RenderAttachments::getResolvedColorView(std::size_t frameIndex) const -> vk::ImageView
{
    return _frames.at(frameIndex).resolvedColorAttachment->getNativeView();
}

auto RenderAttachments::prepareResize(vk::Extent2D extent,
                                      vk::Format colorFormat,
                                      panda::rendering::SampleCount requestedSampleCount)
    -> std::expected<PendingResize, Error>
{
    if (extent.width == 0 || extent.height == 0 || colorFormat == vk::Format::eUndefined)
    {
        return std::unexpected {makeError(ErrorCode::InvalidArgument, "Invalid renderer output extent or format")};
    }
    const auto extentChanged = extent.width != _description.extent.width || extent.height != _description.extent.height;
    const auto formatChanged = colorFormat != _description.colorFormat;
    if (!extentChanged && !formatChanged && requestedSampleCount == _description.requestedSampleCount)
    {
        return PendingResize {.description = _description,
                              .colorAttachments = {},
                              .resolvedColorAttachments = {},
                              .depthAttachments = {},
                              .environmentDepthAttachments = {}};
    }
    const auto sampleCount = supportedSampleCounts(_physicalDevice, colorFormat, _description.depthFormat)
                                 .and_then([&](vk::SampleCountFlags supported) {
                                     return chooseSampleCount(supported, requestedSampleCount);
                                 });
    if (!sampleCount)
    {
        return std::unexpected {sampleCount.error()};
    }
    const auto description = OutputDescription {.extent = extent,
                                                .colorFormat = colorFormat,
                                                .depthFormat = _description.depthFormat,
                                                .sampleCount = *sampleCount,
                                                .requestedSampleCount = requestedSampleCount};
    return createResizeAttachments(description, extentChanged, formatChanged);
}

auto RenderAttachments::ensureShadowAtlasLayers(std::size_t frameIndex, std::uint32_t layerCount)
    -> std::expected<bool, Error>
{
    auto& frame = _frames.at(frameIndex);
    if (layerCount <= frame.shadowMap->getArrayLayers())
    {
        return false;
    }
    auto map = ::panda::detail::TextureResource::createNative(
        _device,
        _pool,
        {.extent = shadowExtent,
         .format = _description.depthFormat,
         .usage = vk::ImageUsageFlagBits::eDepthStencilAttachment | vk::ImageUsageFlagBits::eSampled,
         .arrayLayers = layerCount,
         .createArrayView = true});
    if (!map)
    {
        return std::unexpected {map.error()};
    }
    frame.shadowMap = std::move(*map);
    frame.shadowInitialized = false;
    return true;
}

auto RenderAttachments::createResizeAttachments(const OutputDescription& description,
                                                bool extentChanged,
                                                bool formatChanged) -> std::expected<PendingResize, Error>
{
    const auto sampleCountChanged = description.sampleCount != _description.sampleCount;
    auto depthAttachments = createResizeDepthAttachments(description, extentChanged, sampleCountChanged);
    if (!depthAttachments)
    {
        return std::unexpected {depthAttachments.error()};
    }
    auto colorAttachments = createResizeColorAttachments(description, extentChanged, formatChanged, sampleCountChanged);
    if (!colorAttachments)
    {
        return std::unexpected {colorAttachments.error()};
    }
    return PendingResize {.description = description,
                          .colorAttachments = std::move(colorAttachments->first),
                          .resolvedColorAttachments = std::move(colorAttachments->second),
                          .depthAttachments = std::move(depthAttachments->first),
                          .environmentDepthAttachments = std::move(depthAttachments->second)};
}

auto RenderAttachments::createResizeDepthAttachments(const OutputDescription& description,
                                                     bool extentChanged,
                                                     bool sampleCountChanged) -> std::expected<AttachmentPair, Error>
{
    auto depth = createAttachmentsIf(extentChanged || sampleCountChanged, [&] {
        return createDepthAttachments(description.extent, description.sampleCount);
    });
    if (!depth)
    {
        return std::unexpected {depth.error()};
    }
    auto environmentDepth = createAttachmentsIf(extentChanged, [&] {
        return createEnvironmentDepthAttachments(description.extent);
    });
    if (!environmentDepth)
    {
        return std::unexpected {environmentDepth.error()};
    }
    return AttachmentPair {std::move(*depth), std::move(*environmentDepth)};
}

auto RenderAttachments::createResizeColorAttachments(const OutputDescription& description,
                                                     bool extentChanged,
                                                     bool formatChanged,
                                                     bool sampleCountChanged) -> std::expected<AttachmentPair, Error>
{
    auto color = createAttachmentsIf(extentChanged || formatChanged || sampleCountChanged, [&] {
        return createColorAttachments(description.extent, description.colorFormat, description.sampleCount);
    });
    if (!color)
    {
        return std::unexpected {color.error()};
    }
    auto resolvedColor = createAttachmentsIf(extentChanged || formatChanged, [&] {
        return createResolvedColorAttachments(description.extent);
    });
    if (!resolvedColor)
    {
        return std::unexpected {resolvedColor.error()};
    }
    return AttachmentPair {std::move(*color), std::move(*resolvedColor)};
}

void RenderAttachments::publishResize(PendingResize resize) noexcept
{
    if (depthAttachmentsChanged(_description, resize.description))
    {
        replaceDepthAttachments(std::move(resize.depthAttachments));
    }
    if (environmentDepthAttachmentsChanged(_description, resize.description))
    {
        replaceEnvironmentDepthAttachments(std::move(resize.environmentDepthAttachments));
    }
    if (colorAttachmentsChanged(_description, resize.description))
    {
        replaceColorAttachments(std::move(resize.colorAttachments));
    }
    if (resolvedColorAttachmentsChanged(_description, resize.description))
    {
        replaceResolvedColorAttachments(std::move(resize.resolvedColorAttachments));
    }
    _description = resize.description;
}

void RenderAttachments::replaceDepthAttachments(
    std::vector<std::shared_ptr<::panda::detail::TextureResource>> replacements) noexcept
{
    for (auto index = std::size_t {}; index < _frames.size(); ++index)
    {
        auto& frame = _frames.at(index);
        frame.depthAttachment = std::move(replacements.at(index));
        frame.depthInitialized = false;
    }
}

void RenderAttachments::replaceEnvironmentDepthAttachments(
    std::vector<std::shared_ptr<::panda::detail::TextureResource>> replacements) noexcept
{
    for (auto index = std::size_t {}; index < _frames.size(); ++index)
    {
        auto& frame = _frames.at(index);
        frame.environmentDepthAttachment = std::move(replacements.at(index));
        frame.environmentDepthInitialized = false;
    }
}

void RenderAttachments::replaceColorAttachments(
    std::vector<std::shared_ptr<::panda::detail::TextureResource>> replacements) noexcept
{
    for (auto index = std::size_t {}; index < _frames.size(); ++index)
    {
        auto& frame = _frames.at(index);
        frame.colorAttachment = replacements.empty() ? nullptr : std::move(replacements.at(index));
        frame.colorInitialized = false;
    }
}

void RenderAttachments::replaceResolvedColorAttachments(
    std::vector<std::shared_ptr<::panda::detail::TextureResource>> replacements) noexcept
{
    for (auto index = std::size_t {}; index < _frames.size(); ++index)
    {
        auto& frame = _frames.at(index);
        frame.resolvedColorAttachment = std::move(replacements.at(index));
        frame.resolvedColorInitialized = false;
    }
}

void RenderAttachments::transitionColor(vk::CommandBuffer command, std::size_t frameIndex) const
{
    if (_description.sampleCount == vk::SampleCountFlagBits::e1)
    {
        return;
    }
    const auto& frame = _frames.at(frameIndex);
    const auto barrier = vk::ImageMemoryBarrier2 {
        .srcStageMask = frame.colorInitialized ? vk::PipelineStageFlagBits2::eColorAttachmentOutput
                                               : vk::PipelineStageFlagBits2::eNone,
        .srcAccessMask = frame.colorInitialized ? vk::AccessFlagBits2::eColorAttachmentWrite : vk::AccessFlags2 {},
        .dstStageMask = vk::PipelineStageFlagBits2::eColorAttachmentOutput,
        .dstAccessMask = vk::AccessFlagBits2::eColorAttachmentWrite,
        .oldLayout = frame.colorInitialized ? vk::ImageLayout::eColorAttachmentOptimal : vk::ImageLayout::eUndefined,
        .newLayout = vk::ImageLayout::eColorAttachmentOptimal,
        .srcQueueFamilyIndex = vk::QueueFamilyIgnored,
        .dstQueueFamilyIndex = vk::QueueFamilyIgnored,
        .image = frame.colorAttachment->getNative(),
        .subresourceRange = vk::ImageSubresourceRange {.aspectMask = vk::ImageAspectFlagBits::eColor,
                                                                                                                 .levelCount = 1,
                                                                                                                 .layerCount = 1}
    };
    command.pipelineBarrier2(vk::DependencyInfo {.imageMemoryBarrierCount = 1, .pImageMemoryBarriers = &barrier});
}

void RenderAttachments::transitionResolvedColorToAttachment(vk::CommandBuffer command, std::size_t frameIndex) const
{
    const auto& frame = _frames.at(frameIndex);
    const auto barrier = vk::ImageMemoryBarrier2 {
        .srcStageMask = frame.resolvedColorInitialized ? vk::PipelineStageFlagBits2::eFragmentShader
                                                       : vk::PipelineStageFlagBits2::eNone,
        .srcAccessMask = frame.resolvedColorInitialized ? vk::AccessFlagBits2::eShaderSampledRead : vk::AccessFlags2 {},
        .dstStageMask = vk::PipelineStageFlagBits2::eColorAttachmentOutput,
        .dstAccessMask = vk::AccessFlagBits2::eColorAttachmentWrite,
        .oldLayout =
            frame.resolvedColorInitialized ? vk::ImageLayout::eShaderReadOnlyOptimal : vk::ImageLayout::eUndefined,
        .newLayout = vk::ImageLayout::eColorAttachmentOptimal,
        .srcQueueFamilyIndex = vk::QueueFamilyIgnored,
        .dstQueueFamilyIndex = vk::QueueFamilyIgnored,
        .image = frame.resolvedColorAttachment->getNative(),
        .subresourceRange = vk::ImageSubresourceRange {.aspectMask = vk::ImageAspectFlagBits::eColor,
                                                                                                                      .levelCount = 1,
                                                                                                                      .layerCount = 1}
    };
    command.pipelineBarrier2(vk::DependencyInfo {.imageMemoryBarrierCount = 1, .pImageMemoryBarriers = &barrier});
}

void RenderAttachments::transitionResolvedColorToSampling(vk::CommandBuffer command, std::size_t frameIndex) const
{
    const auto& frame = _frames.at(frameIndex);
    const auto barrier = vk::ImageMemoryBarrier2 {
        .srcStageMask = vk::PipelineStageFlagBits2::eColorAttachmentOutput,
        .srcAccessMask = vk::AccessFlagBits2::eColorAttachmentWrite,
        .dstStageMask = vk::PipelineStageFlagBits2::eFragmentShader,
        .dstAccessMask = vk::AccessFlagBits2::eShaderSampledRead,
        .oldLayout = vk::ImageLayout::eColorAttachmentOptimal,
        .newLayout = vk::ImageLayout::eShaderReadOnlyOptimal,
        .srcQueueFamilyIndex = vk::QueueFamilyIgnored,
        .dstQueueFamilyIndex = vk::QueueFamilyIgnored,
        .image = frame.resolvedColorAttachment->getNative(),
        .subresourceRange = vk::ImageSubresourceRange {.aspectMask = vk::ImageAspectFlagBits::eColor,
                                                       .levelCount = 1,
                                                       .layerCount = 1}
    };
    command.pipelineBarrier2(vk::DependencyInfo {.imageMemoryBarrierCount = 1, .pImageMemoryBarriers = &barrier});
}

void RenderAttachments::transitionDepth(vk::CommandBuffer command, std::size_t frameIndex) const
{
    const auto& frame = _frames.at(frameIndex);
    const auto barrier = vk::ImageMemoryBarrier2 {
        .srcStageMask = frame.depthInitialized ? vk::PipelineStageFlagBits2::eEarlyFragmentTests |
                                                     vk::PipelineStageFlagBits2::eLateFragmentTests
                                               : vk::PipelineStageFlagBits2::eNone,
        .srcAccessMask =
            frame.depthInitialized ? vk::AccessFlagBits2::eDepthStencilAttachmentWrite : vk::AccessFlags2 {},
        .dstStageMask =
            vk::PipelineStageFlagBits2::eEarlyFragmentTests | vk::PipelineStageFlagBits2::eLateFragmentTests,
        .dstAccessMask =
            vk::AccessFlagBits2::eDepthStencilAttachmentRead | vk::AccessFlagBits2::eDepthStencilAttachmentWrite,
        .oldLayout = frame.depthInitialized ? vk::ImageLayout::eDepthAttachmentOptimal : vk::ImageLayout::eUndefined,
        .newLayout = vk::ImageLayout::eDepthAttachmentOptimal,
        .srcQueueFamilyIndex = vk::QueueFamilyIgnored,
        .dstQueueFamilyIndex = vk::QueueFamilyIgnored,
        .image = frame.depthAttachment->getNative(),
        .subresourceRange = vk::ImageSubresourceRange {.aspectMask = vk::ImageAspectFlagBits::eDepth,
                                                                                                           .levelCount = 1,
                                                                                                           .layerCount = 1}
    };
    command.pipelineBarrier2(vk::DependencyInfo {.imageMemoryBarrierCount = 1, .pImageMemoryBarriers = &barrier});
}

void RenderAttachments::transitionEnvironmentDepthForAttachment(vk::CommandBuffer command, std::size_t frameIndex) const
{
    const auto& frame = _frames.at(frameIndex);
    const auto barrier = vk::ImageMemoryBarrier2 {
        .srcStageMask = frame.environmentDepthInitialized ? vk::PipelineStageFlagBits2::eFragmentShader
                                                          : vk::PipelineStageFlagBits2::eNone,
        .srcAccessMask =
            frame.environmentDepthInitialized ? vk::AccessFlagBits2::eShaderSampledRead : vk::AccessFlags2 {},
        .dstStageMask =
            vk::PipelineStageFlagBits2::eEarlyFragmentTests | vk::PipelineStageFlagBits2::eLateFragmentTests,
        .dstAccessMask =
            vk::AccessFlagBits2::eDepthStencilAttachmentRead | vk::AccessFlagBits2::eDepthStencilAttachmentWrite,
        .oldLayout =
            frame.environmentDepthInitialized ? vk::ImageLayout::eDepthReadOnlyOptimal : vk::ImageLayout::eUndefined,
        .newLayout = vk::ImageLayout::eDepthAttachmentOptimal,
        .srcQueueFamilyIndex = vk::QueueFamilyIgnored,
        .dstQueueFamilyIndex = vk::QueueFamilyIgnored,
        .image = frame.environmentDepthAttachment->getNative(),
        .subresourceRange = vk::ImageSubresourceRange {.aspectMask = vk::ImageAspectFlagBits::eDepth,
                                                                                                            .levelCount = 1,
                                                                                                            .layerCount = 1}
    };
    command.pipelineBarrier2(vk::DependencyInfo {.imageMemoryBarrierCount = 1, .pImageMemoryBarriers = &barrier});
}

void RenderAttachments::transitionEnvironmentDepthForSampling(vk::CommandBuffer command, std::size_t frameIndex) const
{
    const auto& frame = _frames.at(frameIndex);
    const auto barrier = vk::ImageMemoryBarrier2 {
        .srcStageMask =
            vk::PipelineStageFlagBits2::eEarlyFragmentTests | vk::PipelineStageFlagBits2::eLateFragmentTests,
        .srcAccessMask = vk::AccessFlagBits2::eDepthStencilAttachmentWrite,
        .dstStageMask = vk::PipelineStageFlagBits2::eFragmentShader,
        .dstAccessMask = vk::AccessFlagBits2::eShaderSampledRead,
        .oldLayout = vk::ImageLayout::eDepthAttachmentOptimal,
        .newLayout = vk::ImageLayout::eDepthReadOnlyOptimal,
        .srcQueueFamilyIndex = vk::QueueFamilyIgnored,
        .dstQueueFamilyIndex = vk::QueueFamilyIgnored,
        .image = frame.environmentDepthAttachment->getNative(),
        .subresourceRange = vk::ImageSubresourceRange {.aspectMask = vk::ImageAspectFlagBits::eDepth,
                                                       .levelCount = 1,
                                                       .layerCount = 1}
    };
    command.pipelineBarrier2(vk::DependencyInfo {.imageMemoryBarrierCount = 1, .pImageMemoryBarriers = &barrier});
}

void RenderAttachments::transitionShadowForAttachment(vk::CommandBuffer command, std::size_t frameIndex) const
{
    const auto& frame = _frames.at(frameIndex);
    const auto barrier = vk::ImageMemoryBarrier2 {
        .srcStageMask =
            frame.shadowInitialized ? vk::PipelineStageFlagBits2::eFragmentShader : vk::PipelineStageFlagBits2::eNone,
        .srcAccessMask = frame.shadowInitialized ? vk::AccessFlagBits2::eShaderSampledRead : vk::AccessFlags2 {},
        .dstStageMask =
            vk::PipelineStageFlagBits2::eEarlyFragmentTests | vk::PipelineStageFlagBits2::eLateFragmentTests,
        .dstAccessMask =
            vk::AccessFlagBits2::eDepthStencilAttachmentRead | vk::AccessFlagBits2::eDepthStencilAttachmentWrite,
        .oldLayout = frame.shadowInitialized ? vk::ImageLayout::eDepthReadOnlyOptimal : vk::ImageLayout::eUndefined,
        .newLayout = vk::ImageLayout::eDepthAttachmentOptimal,
        .srcQueueFamilyIndex = vk::QueueFamilyIgnored,
        .dstQueueFamilyIndex = vk::QueueFamilyIgnored,
        .image = frame.shadowMap->getNative(),
        .subresourceRange = vk::ImageSubresourceRange {.aspectMask = vk::ImageAspectFlagBits::eDepth,
                                                                                                               .levelCount = 1,
                                                                                                               .layerCount = frame.shadowMap->getArrayLayers()}
    };
    command.pipelineBarrier2(vk::DependencyInfo {.imageMemoryBarrierCount = 1, .pImageMemoryBarriers = &barrier});
}

void RenderAttachments::transitionShadowForSampling(vk::CommandBuffer command, std::size_t frameIndex) const
{
    const auto& frame = _frames.at(frameIndex);
    const auto barrier = vk::ImageMemoryBarrier2 {
        .srcStageMask =
            vk::PipelineStageFlagBits2::eEarlyFragmentTests | vk::PipelineStageFlagBits2::eLateFragmentTests,
        .srcAccessMask = vk::AccessFlagBits2::eDepthStencilAttachmentWrite,
        .dstStageMask = vk::PipelineStageFlagBits2::eFragmentShader,
        .dstAccessMask = vk::AccessFlagBits2::eShaderSampledRead,
        .oldLayout = vk::ImageLayout::eDepthAttachmentOptimal,
        .newLayout = vk::ImageLayout::eDepthReadOnlyOptimal,
        .srcQueueFamilyIndex = vk::QueueFamilyIgnored,
        .dstQueueFamilyIndex = vk::QueueFamilyIgnored,
        .image = frame.shadowMap->getNative(),
        .subresourceRange = vk::ImageSubresourceRange {.aspectMask = vk::ImageAspectFlagBits::eDepth,
                                                       .levelCount = 1,
                                                       .layerCount = frame.shadowMap->getArrayLayers()}
    };
    command.pipelineBarrier2(vk::DependencyInfo {.imageMemoryBarrierCount = 1, .pImageMemoryBarriers = &barrier});
}

void RenderAttachments::markSubmitted(std::size_t frameIndex, bool environmentDepthWritten) noexcept
{
    auto& frame = _frames.at(frameIndex);
    frame.colorInitialized = _description.sampleCount != vk::SampleCountFlagBits::e1;
    frame.resolvedColorInitialized = true;
    frame.depthInitialized = true;
    frame.shadowInitialized = true;
    frame.environmentDepthInitialized = frame.environmentDepthInitialized || environmentDepthWritten;
}
}
