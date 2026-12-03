#include "GuiOverlay.hpp"

#ifdef PANDA_HAS_IMGUI

#    include <backends/imgui_impl_vulkan.h>
#    include <imgui.h>
#    include <vulkan/vulkan_core.h>

#    include <cstdint>
#    include <expected>
#    include <memory>
#    include <optional>
#    include <panda/base/Error.hpp>
#    include <panda/diagnostics/Logger.hpp>
#    include <string>
#    include <utility>
#    include <vulkan/vulkan.hpp>

#    include "VulkanHpp.hpp"  // IWYU pragma: keep

namespace panda::core::vulkan::presentation
{
namespace
{
constexpr auto imguiDescriptorPoolSize = std::uint32_t {64};
constexpr auto imguiMinimumImageCount = std::uint32_t {2};
constexpr auto defaultImGuiFrameDeltaSeconds = 1.0F / 60.0F;

// ImGui's Vulkan result callback has no userdata; route it to the active overlay operation.
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables)
thread_local auto activeGuiOverlay = static_cast<GuiOverlay*>(nullptr);

class GuiCallbackScope final
{
public:
    explicit GuiCallbackScope(GuiOverlay* overlay) noexcept
        : _previous {activeGuiOverlay}
    {
        activeGuiOverlay = overlay;
    }

    GuiCallbackScope(const GuiCallbackScope&) = delete;
    auto operator=(const GuiCallbackScope&) -> GuiCallbackScope& = delete;
    GuiCallbackScope(GuiCallbackScope&&) = delete;
    auto operator=(GuiCallbackScope&&) -> GuiCallbackScope& = delete;

    ~GuiCallbackScope()
    {
        activeGuiOverlay = _previous;
    }

private:
    GuiOverlay* _previous;
};

auto asVulkanFormat(vk::Format format) -> VkFormat
{
    return static_cast<VkFormat>(format);
}

auto makePipelineRenderingInfo(const VkFormat& attachmentFormat) -> VkPipelineRenderingCreateInfoKHR
{
    return {.sType = VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO_KHR,
            .pNext = nullptr,
            .viewMask = 0,
            .colorAttachmentCount = 1,
            .pColorAttachmentFormats = &attachmentFormat,
            .depthAttachmentFormat = VK_FORMAT_UNDEFINED,
            .stencilAttachmentFormat = VK_FORMAT_UNDEFINED};
}

struct GuiRendererConfiguration
{
    vk::Instance instance;
    vk::PhysicalDevice physicalDevice;
    vk::Device device;
    vk::Queue queue;
    std::uint32_t queueFamily;
    std::uint32_t imageCount;
};

void configureRendererBackend(ImGui_ImplVulkan_InitInfo& info, const GuiRendererConfiguration& configuration)
{
    info.ApiVersion = VK_API_VERSION_1_3;
    info.Instance = static_cast<VkInstance>(configuration.instance);
    info.PhysicalDevice = static_cast<VkPhysicalDevice>(configuration.physicalDevice);
    info.Device = static_cast<VkDevice>(configuration.device);
    info.QueueFamily = configuration.queueFamily;
    info.Queue = static_cast<VkQueue>(configuration.queue);
    info.DescriptorPoolSize = imguiDescriptorPoolSize;
    info.MinImageCount = imguiMinimumImageCount;
    info.ImageCount = configuration.imageCount;
    info.UseDynamicRendering = true;
    info.PipelineInfoMain.MSAASamples = VK_SAMPLE_COUNT_1_BIT;
}
}

GuiOverlay::GuiOverlay(const GuiOverlayCreateInfo& info, vk::Queue queue) noexcept
    : _instance {info.instance},
      _physicalDevice {info.physicalDevice},
      _device {*info.device},
      _queue {queue},
      _queueFamily {info.queueFamily}
{
}

GuiOverlay::~GuiOverlay()
{
    if (_context == nullptr)
    {
        return;
    }
    ImGui::SetCurrentContext(_context);
    shutdownRenderer();
    ImGui::DestroyContext(_context);
}

auto GuiOverlay::create(const GuiOverlayCreateInfo& info) -> Result<std::shared_ptr<GuiOverlay>>
{
    auto queue = info.device.getQueue(info.queueFamily, 0);
    auto overlay = std::shared_ptr<GuiOverlay> {
        new GuiOverlay {info, *queue}
    };
    overlay->_context = ImGui::CreateContext();
    if (overlay->_context == nullptr)
    {
        return std::unexpected {makeError(ErrorCode::ResourceExhausted, "Could not create the ImGui context")};
    }
    ImGui::SetCurrentContext(overlay->_context);
    if (info.colorFormat)
    {
        if (const auto initialized = overlay->initializeRenderer(*info.colorFormat, info.imageCount); !initialized)
        {
            return std::unexpected {initialized.error()};
        }
    }
    return overlay;
}

auto GuiOverlay::getContext() const noexcept -> ImGuiContext*
{
    return _context;
}

auto GuiOverlay::initializeRenderer(vk::Format colorFormat, std::uint32_t imageCount) -> Result<void>
{
    ImGui::SetCurrentContext(_context);
    if (imageCount < imguiMinimumImageCount)
    {
        return std::unexpected {makeError(ErrorCode::Unsupported, "ImGui requires at least two swapchain images")};
    }
    shutdownRenderer();
    if (const auto initialized = initializeRendererBackend(colorFormat, imageCount); !initialized)
    {
        return initialized;
    }
    _colorFormat = colorFormat;
    _imageCount = imageCount;
    return {};
}

auto GuiOverlay::initializeRendererBackend(vk::Format colorFormat, std::uint32_t imageCount) -> Result<void>
{
    auto attachmentFormat = asVulkanFormat(colorFormat);
    const auto renderingInfo = makePipelineRenderingInfo(attachmentFormat);
    auto info = ImGui_ImplVulkan_InitInfo {};
    configureRendererBackend(info,
                             GuiRendererConfiguration {.instance = _instance,
                                                       .physicalDevice = _physicalDevice,
                                                       .device = _device,
                                                       .queue = _queue,
                                                       .queueFamily = _queueFamily,
                                                       .imageCount = imageCount});
    info.PipelineInfoMain.PipelineRenderingCreateInfo = renderingInfo;
    info.CheckVkResultFn = checkVulkanResult;
    _callbackError.reset();
    {
        const auto callbackScope = GuiCallbackScope {this};
        if (!ImGui_ImplVulkan_Init(&info))
        {
            return std::unexpected {
                makeError(ErrorCode::BackendFailure, "Could not initialize the ImGui Vulkan renderer")};
        }
        _rendererInitialized = true;
    }
    return takeCallbackError();
}

void GuiOverlay::shutdownRenderer() noexcept
{
    if (_rendererInitialized)
    {
        ImGui_ImplVulkan_Shutdown();
        _rendererInitialized = false;
    }
}

auto GuiOverlay::beginFrame(vk::Extent2D displayExtent) -> Result<void>
{
    if (displayExtent.width == 0 || displayExtent.height == 0)
    {
        return std::unexpected {makeError(ErrorCode::InvalidArgument, "ImGui frame extent must be nonzero")};
    }
    if (_frameActive)
    {
        return std::unexpected {makeError(ErrorCode::InvalidArgument, "An ImGui frame is already active")};
    }
    ImGui::SetCurrentContext(_context);
    _drawDataReady = false;
    if (_rendererInitialized)
    {
        if (const auto result = beginRendererFrame(); !result)
        {
            return result;
        }
    }
    beginImGuiCoreFrame(displayExtent);
    return {};
}

void GuiOverlay::beginImGuiCoreFrame(vk::Extent2D displayExtent)
{
    auto& imguiIo = ImGui::GetIO();
    imguiIo.DisplaySize = {static_cast<float>(displayExtent.width), static_cast<float>(displayExtent.height)};
    if (imguiIo.DeltaTime <= 0.0F)
    {
        imguiIo.DeltaTime = defaultImGuiFrameDeltaSeconds;
    }
    ImGui::NewFrame();
    _frameActive = true;
}

auto GuiOverlay::beginRendererFrame() -> Result<void>
{
    _callbackError.reset();
    {
        const auto callbackScope = GuiCallbackScope {this};
        ImGui_ImplVulkan_NewFrame();
    }
    return takeCallbackError();
}

auto GuiOverlay::finishFrame() -> Result<void>
{
    if (!_frameActive)
    {
        return std::unexpected {makeError(ErrorCode::InvalidArgument, "No ImGui frame is active")};
    }
    ImGui::SetCurrentContext(_context);
    ImGui::Render();
    _frameActive = false;
    _drawDataReady = true;
    return {};
}

void GuiOverlay::discardFrame() noexcept
{
    if (_frameActive)
    {
        ImGui::SetCurrentContext(_context);
        ImGui::EndFrame();
        _frameActive = false;
    }
    _drawDataReady = false;
}

void GuiOverlay::discardDrawData() noexcept
{
    _drawDataReady = false;
}

auto GuiOverlay::setSwapchain(vk::Format colorFormat, std::uint32_t imageCount) -> Result<void>
{
    if (_rendererInitialized && _colorFormat == colorFormat && _imageCount == imageCount)
    {
        return {};
    }
    return initializeRenderer(colorFormat, imageCount);
}

auto GuiOverlay::record(vk::CommandBuffer command, const GuiOverlayRenderTarget& target) -> Result<void>
{
    ImGui::SetCurrentContext(_context);
    if (!_drawDataReady)
    {
        return {};
    }
    _drawDataReady = false;
    if (const auto initialized = setSwapchain(target.colorFormat, target.imageCount); !initialized)
    {
        return initialized;
    }
    auto* const drawData = ImGui::GetDrawData();
    if (drawData == nullptr || drawData->CmdListsCount == 0)
    {
        return {};
    }

    return recordDrawData(command, target, drawData);
}

auto GuiOverlay::recordDrawData(vk::CommandBuffer command, const GuiOverlayRenderTarget& target, ImDrawData* drawData)
    -> Result<void>
{
    beginTargetRendering(command, target);
    _callbackError.reset();
    {
        const auto callbackScope = GuiCallbackScope {this};
        ImGui_ImplVulkan_RenderDrawData(drawData, static_cast<VkCommandBuffer>(command));
    }
    command.endRendering();
    return takeCallbackError();
}

void GuiOverlay::beginTargetRendering(vk::CommandBuffer command, const GuiOverlayRenderTarget& target)
{
    const auto barrier = vk::ImageMemoryBarrier2 {
        .srcStageMask = vk::PipelineStageFlagBits2::eColorAttachmentOutput,
        .srcAccessMask = vk::AccessFlagBits2::eColorAttachmentWrite,
        .dstStageMask = vk::PipelineStageFlagBits2::eColorAttachmentOutput,
        .dstAccessMask = vk::AccessFlagBits2::eColorAttachmentRead | vk::AccessFlagBits2::eColorAttachmentWrite,
        .oldLayout = vk::ImageLayout::eColorAttachmentOptimal,
        .newLayout = vk::ImageLayout::eColorAttachmentOptimal,
        .srcQueueFamilyIndex = vk::QueueFamilyIgnored,
        .dstQueueFamilyIndex = vk::QueueFamilyIgnored,
        .image = target.image,
        .subresourceRange = vk::ImageSubresourceRange {.aspectMask = vk::ImageAspectFlagBits::eColor,
                                                       .levelCount = 1,
                                                       .layerCount = 1}
    };
    command.pipelineBarrier2(vk::DependencyInfo {.imageMemoryBarrierCount = 1, .pImageMemoryBarriers = &barrier});

    const auto attachment = vk::RenderingAttachmentInfo {.imageView = target.imageView,
                                                         .imageLayout = vk::ImageLayout::eColorAttachmentOptimal,
                                                         .loadOp = vk::AttachmentLoadOp::eLoad,
                                                         .storeOp = vk::AttachmentStoreOp::eStore};
    command.beginRendering(vk::RenderingInfo {.renderArea = vk::Rect2D {.extent = target.extent},
                                              .layerCount = 1,
                                              .colorAttachmentCount = 1,
                                              .pColorAttachments = &attachment});
}

auto GuiOverlay::takeCallbackError() -> Result<void>
{
    if (!_callbackError)
    {
        return {};
    }
    auto error = std::move(*_callbackError);
    _callbackError.reset();
    return std::unexpected {std::move(error)};
}

void GuiOverlay::checkVulkanResult(VkResult result)
{
    if (result == VK_SUCCESS)
    {
        return;
    }
    const auto message = std::string {"Dear ImGui Vulkan backend returned VkResult "} + std::to_string(result);
    if (activeGuiOverlay != nullptr)
    {
        activeGuiOverlay->_callbackError = makeError(ErrorCode::BackendFailure, message);
        return;
    }
    log::error("{}", message);
}
}

#endif
