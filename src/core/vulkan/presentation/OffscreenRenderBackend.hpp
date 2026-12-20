#pragma once

// clang-format off
#include "VulkanHpp.hpp" // IWYU pragma: keep
#include <vulkan/vulkan.hpp>
// clang-format on

#include <cstddef>
#include <cstdint>
#include <expected>
#include <memory>
#include <optional>
#include <panda/Error.hpp>
#include <panda/image/Rgba8Image.hpp>
#include <panda/rendering/FrameResult.hpp>
#include <panda/rendering/OffscreenTarget.hpp>
#include <panda/rendering/RenderFrame.hpp>
#include <panda/rendering/RenderView.hpp>
#include <panda/rendering/SampleCount.hpp>
#include <panda/rendering/TextureFilteringPreset.hpp>
#include <panda/submission/CompletionPoint.hpp>
#include <vector>

#include "SubmissionQueue.hpp"
#include "performance/PerformanceManagerImpl.hpp"
#include "presentation/FrameExecution.hpp"
#include "resources/OffscreenTargetResource.hpp"
#include "resources/memory/MemoryPool.hpp"

namespace panda::detail
{
class BufferResource;
}

namespace panda::core::vulkan::presentation
{
class GuiOverlay;

struct OffscreenRenderBackendCreateInfo
{
    vk::PhysicalDevice physicalDevice;
    const vk::raii::Device& device;
    std::uint32_t queueFamily;
    ::panda::detail::SubmissionQueue& submissions;
    resources::MemoryPool& pool;
    ::panda::detail::PerformanceManagerImpl* performance {nullptr};
    std::shared_ptr<panda::rendering::TextureFilteringPreset> textureFilteringPreset;
    std::shared_ptr<GuiOverlay> guiOverlay;
    std::uint32_t maxLights;
};

struct WindowCaptureOutput
{
    vk::Image image;
    vk::ImageView imageView;
    vk::Extent2D extent;
    vk::Format format;
    bool initialized {false};
    std::uint32_t imageCount;
};

struct WindowCaptureRequest
{
    const panda::rendering::RenderView& view;
    const panda::rendering::OffscreenTarget& target;
    WindowCaptureOutput output;
    vk::Semaphore acquire;
    vk::Semaphore finished;
    std::uint64_t& submittedValue;
    std::optional<std::size_t>& submittedPerformanceSlot;
};

struct ReadbackTicket
{
    std::uint64_t id {};
    panda::submission::CompletionPoint completion;
};

class OffscreenRenderBackend final
{
public:
    explicit OffscreenRenderBackend(const OffscreenRenderBackendCreateInfo& info);
    OffscreenRenderBackend(const OffscreenRenderBackend&) = delete;
    auto operator=(const OffscreenRenderBackend&) -> OffscreenRenderBackend& = delete;
    OffscreenRenderBackend(OffscreenRenderBackend&&) = delete;
    auto operator=(OffscreenRenderBackend&&) -> OffscreenRenderBackend& = delete;
    ~OffscreenRenderBackend();

    [[nodiscard]] auto initialize() -> std::expected<void, Error>;
    [[nodiscard]] auto getSupportedSampleCounts() const -> Result<std::vector<panda::rendering::SampleCount>>;
    [[nodiscard]] auto getImGuiContext() const noexcept -> ImGuiContext*;
    [[nodiscard]] auto beginImGuiFrame(vk::Extent2D extent) -> Result<void>;
    [[nodiscard]] auto finishImGuiFrame() -> Result<void>;
    void discardImGuiFrame() noexcept;
    void discardImGuiDrawData() noexcept;
    [[nodiscard]] auto render(const panda::rendering::RenderView& view,
                              const panda::rendering::OffscreenTarget& target,
                              std::optional<std::size_t>& submittedPerformanceSlot)
        -> std::expected<panda::rendering::FrameResult, Error>;
    [[nodiscard]] auto renderWithCapture(const WindowCaptureRequest& request)
        -> std::expected<panda::rendering::FrameResult, Error>;
    [[nodiscard]] auto beginReadback(const std::shared_ptr<::panda::detail::OffscreenTargetResource>& targetResource,
                                     panda::submission::CompletionPoint completion) -> Result<ReadbackTicket>;
    [[nodiscard]] auto tryReadback(std::uint64_t id) -> Result<std::optional<panda::image::Rgba8Image>>;
    void abandonReadback(std::uint64_t id) noexcept;
    [[nodiscard]] auto hasActiveReadbackRequest() const noexcept -> bool;
    [[nodiscard]] auto drain() -> std::expected<void, Error>;

private:
    struct FrameRequest
    {
        const panda::rendering::RenderView& view;
        const panda::rendering::OffscreenTarget& target;
        std::optional<std::size_t>& submittedPerformanceSlot;
        const WindowCaptureOutput* windowOutput {nullptr};
        vk::Semaphore acquire {};
        vk::Semaphore finished {};
        std::uint64_t* submittedValue {nullptr};
    };

    struct PendingReadback
    {
        std::uint64_t id;
        vk::raii::CommandPool commandPool {nullptr};
        vk::CommandBuffer command {};
        std::shared_ptr<::panda::detail::BufferResource> buffer;
        std::shared_ptr<::panda::detail::OffscreenTargetResource> target;
        vk::Extent2D extent {};
        std::uint64_t completion {0};
        bool requestActive {true};
    };

    [[nodiscard]] auto recordFrame(std::size_t slotIndex,
                                   const std::shared_ptr<::panda::detail::OffscreenTargetResource>& target,
                                   const FrameRequest& request) -> std::expected<void, Error>;
    [[nodiscard]] auto finishFrameRecording(std::size_t slotIndex,
                                            vk::CommandBuffer command,
                                            const std::shared_ptr<::panda::detail::OffscreenTargetResource>& target,
                                            const FrameRequest& request) -> Result<void>;
    [[nodiscard]] auto renderInternal(const FrameRequest& request)
        -> std::expected<panda::rendering::FrameResult, Error>;
    [[nodiscard]] auto submitFrame(std::size_t slotIndex,
                                   const std::shared_ptr<::panda::detail::OffscreenTargetResource>& target,
                                   const FrameRequest& request) -> std::expected<panda::rendering::FrameResult, Error>;
    [[nodiscard]] auto submitReadbackCommands(const std::shared_ptr<::panda::detail::OffscreenTargetResource>& target,
                                              std::shared_ptr<::panda::detail::BufferResource> buffer,
                                              vk::Extent2D extent,
                                              std::uint64_t id) -> Result<ReadbackTicket>;
    [[nodiscard]] auto collectAbandonedReadback() -> Result<void>;
    [[nodiscard]] auto waitPendingReadback() -> std::expected<void, Error>;
    [[nodiscard]] static auto copyReadbackBytes(const ::panda::detail::BufferResource& buffer, vk::Extent2D extent)
        -> std::expected<panda::image::Rgba8Image, Error>;

    vk::PhysicalDevice _physicalDevice;
    const vk::raii::Device& _device;
    std::uint32_t _queueFamily;
    ::panda::detail::SubmissionQueue& _submissions;
    resources::MemoryPool& _pool;
    ::panda::detail::PerformanceManagerImpl* _performance;
    std::shared_ptr<panda::rendering::TextureFilteringPreset> _textureFilteringPreset;
    std::shared_ptr<GuiOverlay> _guiOverlay;
    std::uint32_t _maxLights;
    std::unique_ptr<FrameExecution> _execution;
    std::optional<PendingReadback> _pendingReadback;
    std::uint64_t _nextReadbackId {1};
    std::size_t _nextSlot {0};
    bool _imguiFrameActive {false};
};
}
