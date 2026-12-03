#pragma once

#include <panda/base/Error.hpp>

// clang-format off
#include "VulkanHpp.hpp" // IWYU pragma: keep
#include <vulkan/vulkan.hpp>
// clang-format on

#include <cstdint>
#include <memory>
#include <optional>

struct ImGuiContext;
struct ImDrawData;

namespace panda::core::vulkan::presentation
{
struct GuiOverlayCreateInfo
{
    vk::Instance instance;
    vk::PhysicalDevice physicalDevice;
    const vk::raii::Device& device;
    std::uint32_t queueFamily;
    std::optional<vk::Format> colorFormat;
    std::uint32_t imageCount;
};

struct GuiOverlayRenderTarget
{
    vk::Image image;
    vk::ImageView imageView;
    vk::Extent2D extent;
    vk::Format colorFormat;
    std::uint32_t imageCount;
};

class GuiOverlay final
{
public:
    [[nodiscard]] static auto create(const GuiOverlayCreateInfo& info) -> Result<std::shared_ptr<GuiOverlay>>;

    GuiOverlay(const GuiOverlay&) = delete;
    auto operator=(const GuiOverlay&) -> GuiOverlay& = delete;
    GuiOverlay(GuiOverlay&&) = delete;
    auto operator=(GuiOverlay&&) -> GuiOverlay& = delete;
    ~GuiOverlay();

    [[nodiscard]] auto getContext() const noexcept -> ImGuiContext*;
    [[nodiscard]] auto beginFrame(vk::Extent2D displayExtent) -> Result<void>;
    [[nodiscard]] auto finishFrame() -> Result<void>;
    void discardFrame() noexcept;
    void discardDrawData() noexcept;
    [[nodiscard]] auto setSwapchain(vk::Format colorFormat, std::uint32_t imageCount) -> Result<void>;
    [[nodiscard]] auto record(vk::CommandBuffer command, const GuiOverlayRenderTarget& target) -> Result<void>;

private:
    GuiOverlay(const GuiOverlayCreateInfo& info, vk::Queue queue) noexcept;

    [[nodiscard]] auto initializeRenderer(vk::Format colorFormat, std::uint32_t imageCount) -> Result<void>;
    [[nodiscard]] auto initializeRendererBackend(vk::Format colorFormat, std::uint32_t imageCount) -> Result<void>;
    void shutdownRenderer() noexcept;
    [[nodiscard]] auto beginRendererFrame() -> Result<void>;
    void beginImGuiCoreFrame(vk::Extent2D displayExtent);
    [[nodiscard]] auto recordDrawData(vk::CommandBuffer command,
                                      const GuiOverlayRenderTarget& target,
                                      ImDrawData* drawData) -> Result<void>;
    static void beginTargetRendering(vk::CommandBuffer command, const GuiOverlayRenderTarget& target);
    [[nodiscard]] auto takeCallbackError() -> Result<void>;
    static void checkVulkanResult(VkResult result);

    vk::Instance _instance;
    vk::PhysicalDevice _physicalDevice;
    vk::Device _device;
    vk::Queue _queue;
    std::uint32_t _queueFamily;
    ImGuiContext* _context {nullptr};
    std::optional<vk::Format> _colorFormat;
    std::uint32_t _imageCount {0};
    std::optional<Error> _callbackError;
    bool _rendererInitialized {false};
    bool _frameActive {false};
    bool _drawDataReady {false};
};
}
