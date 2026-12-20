#pragma once
#include <panda/Error.hpp>

// clang-format off
#include "VulkanHpp.hpp" // IWYU pragma: keep
#include <vulkan/vulkan.hpp>
// clang-format on

#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <memory>
#include <optional>
#include <panda/EngineOptions.hpp>
#include <panda/rendering/FrameResult.hpp>
#include <panda/rendering/OffscreenTarget.hpp>
#include <panda/rendering/RenderView.hpp>
#include <panda/rendering/SampleCount.hpp>
#include <panda/rendering/TextureFilteringPreset.hpp>
#include <panda/vulkan/WindowSurface.hpp>
#include <vector>

#include "SubmissionQueue.hpp"
#include "performance/PerformanceManagerImpl.hpp"
#include "presentation/FrameExecution.hpp"
#include "presentation/SwapchainGeneration.hpp"
#include "resources/memory/MemoryPool.hpp"

struct ImGuiContext;

namespace panda::core::vulkan
{
namespace api_detail = ::panda::detail;

enum class SwapchainMaintenance : std::uint8_t;

namespace presentation
{
class OffscreenRenderBackend;
class GuiOverlay;
}

struct WindowPresentationCreateInfo
{
    vk::Instance instance;
    vk::PhysicalDevice physicalDevice;
    const vk::raii::Device& device;
    vk::SurfaceKHR surface;
    const panda::vulkan::WindowSurface& window;
    std::uint32_t queueFamily;
    std::uint32_t presentQueueFamily;
    SwapchainMaintenance maintenance;
    api_detail::SubmissionQueue& submissions;
    resources::MemoryPool* pool {nullptr};
    api_detail::PerformanceManagerImpl* performance {nullptr};
    std::shared_ptr<panda::rendering::TextureFilteringPreset> textureFilteringPreset;
    std::shared_ptr<presentation::GuiOverlay> guiOverlay;
    EngineOptions::PresentationMode presentationMode {EngineOptions::PresentationMode::Fifo};
    std::uint32_t maxLights;
};

struct CaptureFrameRequest
{
    const panda::rendering::RenderView& view;
    const panda::rendering::OffscreenTarget& target;
    presentation::OffscreenRenderBackend& rendering;
    std::optional<std::size_t>& submittedPerformanceSlot;
};

class WindowPresentation final
{
public:
    [[nodiscard]] static auto create(const WindowPresentationCreateInfo& info)
        -> std::expected<std::unique_ptr<WindowPresentation>, Error>;

    WindowPresentation(const WindowPresentation&) = delete;
    auto operator=(const WindowPresentation&) -> WindowPresentation& = delete;
    WindowPresentation(WindowPresentation&&) = delete;
    auto operator=(WindowPresentation&&) -> WindowPresentation& = delete;
    ~WindowPresentation();

    [[nodiscard]] auto getSupportedPresentationModes() const -> Result<std::vector<EngineOptions::PresentationMode>>;
    [[nodiscard]] auto getRequestedPresentationMode() const noexcept -> EngineOptions::PresentationMode;
    [[nodiscard]] auto getEffectivePresentationMode() const noexcept -> std::optional<EngineOptions::PresentationMode>;
    [[nodiscard]] auto requestPresentationMode(EngineOptions::PresentationMode mode) -> Result<void>;

    [[nodiscard]] auto render(const panda::rendering::RenderView& view)
        -> std::expected<panda::rendering::FrameResult, Error>;
    [[nodiscard]] auto render(const panda::rendering::RenderView& view,
                              std::optional<std::size_t>& submittedPerformanceSlot)
        -> std::expected<panda::rendering::FrameResult, Error>;
    [[nodiscard]] auto renderWithCapture(const CaptureFrameRequest& request)
        -> std::expected<panda::rendering::FrameResult, Error>;
    [[nodiscard]] auto drain() -> std::expected<void, Error>;

    [[nodiscard]] auto getImGuiContext() const noexcept -> ImGuiContext*;
    [[nodiscard]] auto beginImGuiFrame() -> Result<void>;
    [[nodiscard]] auto finishImGuiFrame() -> Result<void>;
    void discardImGuiFrame() noexcept;
    void discardImGuiDrawData() noexcept;
    [[nodiscard]] auto isImGuiFrameActive() const noexcept -> bool;

private:
    struct AcquiredImage
    {
        enum class Status : std::uint8_t
        {
            Ready,
            Skipped,
            RecreatePending
        };

        Status status {Status::Skipped};
        std::uint32_t index {0};
        bool suboptimal {false};
    };

    struct FrameSelection
    {
        std::size_t slotIndex {0};
        std::uint32_t imageIndex {0};
    };

    struct PendingImageRecovery
    {
        std::uint32_t index;
        bool replaceRenderFinished;
        bool releaseFailed {false};
    };

    explicit WindowPresentation(const WindowPresentationCreateInfo& info);

    [[nodiscard]] auto initialize(const WindowPresentationCreateInfo& info) -> std::expected<void, Error>;
    [[nodiscard]] auto initializeImGui() -> std::expected<void, Error>;
    [[nodiscard]] auto initializeFrameResources(const WindowPresentationCreateInfo& info) -> std::expected<void, Error>;
    [[nodiscard]] auto initializeAcquireSemaphores() -> std::expected<void, Error>;
    [[nodiscard]] auto initializeWindowPresentation() -> std::expected<void, Error>;
    [[nodiscard]] auto verifyReleaseFunction() const -> std::expected<void, Error>;
    [[nodiscard]] auto initializeAcquireSemaphore(vk::raii::Semaphore& semaphore) const -> std::expected<void, Error>;
    [[nodiscard]] auto recreate(glm::uvec2 requested) -> std::expected<void, Error>;
    [[nodiscard]] auto updateGuiOverlaySwapchain() -> std::expected<void, Error>;
    [[nodiscard]] auto beginWindowImGuiFrame() -> Result<void>;
    void handleGenerationFailure(const SwapchainGenerationError& failure);
    [[nodiscard]] auto recordFrame(std::size_t slotIndex,
                                   const SwapchainImage& image,
                                   const panda::rendering::RenderView& view) -> std::expected<void, Error>;
    [[nodiscard]] auto recordGuiOverlay(vk::CommandBuffer command,
                                        const SwapchainImage& image,
                                        const SwapchainGeneration& generation) -> Result<void>;
    [[nodiscard]] auto waitCompletion(std::uint64_t value) const -> std::expected<void, Error>;
    [[nodiscard]] auto waitPresentation() -> std::expected<void, Error>;
    [[nodiscard]] auto activeGeneration() -> SwapchainGeneration&;
    [[nodiscard]] auto activeGeneration() const -> const SwapchainGeneration&;
    [[nodiscard]] auto ensureWindowGeneration(glm::uvec2 requested) -> std::expected<void, Error>;
    [[nodiscard]] auto prepareWindowFrame() -> std::expected<bool, Error>;
    [[nodiscard]] static auto nonReadyFrameResult(AcquiredImage::Status status)
        -> std::optional<panda::rendering::FrameResult>;
    [[nodiscard]] auto executeAcquiredFrame(std::size_t slotIndex,
                                            const panda::rendering::RenderView& view,
                                            std::optional<std::size_t>& submittedPerformanceSlot)
        -> std::expected<panda::rendering::FrameResult, Error>;
    [[nodiscard]] auto submitAcquiredFrame(const AcquiredImage& acquired,
                                           std::size_t slotIndex,
                                           const panda::rendering::RenderView& view,
                                           std::optional<std::size_t>& submittedPerformanceSlot)
        -> std::expected<panda::rendering::FrameResult, Error>;
    [[nodiscard]] auto executeAcquiredCaptureFrame(const CaptureFrameRequest& request)
        -> std::expected<panda::rendering::FrameResult, Error>;
    [[nodiscard]] auto submitAcquiredCaptureFrame(const AcquiredImage& acquired, const CaptureFrameRequest& request)
        -> std::expected<panda::rendering::FrameResult, Error>;
    [[nodiscard]] auto acquireFrame(std::size_t slotIndex) -> std::expected<AcquiredImage, Error>;
    [[nodiscard]] auto interpretAcquiredImage(vk::Result result, std::uint32_t index)
        -> std::expected<AcquiredImage, Error>;
    [[nodiscard]] auto waitImageFence(vk::Fence fence) -> vk::Result;
    [[nodiscard]] auto waitImage(std::size_t slotIndex, std::uint32_t index) -> std::expected<void, Error>;
    [[nodiscard]] auto submitRecordedFrame(std::size_t slotIndex, const SwapchainImage& image) -> Result<std::uint64_t>;
    [[nodiscard]] auto submitFrame(std::size_t slotIndex,
                                   SwapchainImage& image,
                                   FrameSelection selection,
                                   const panda::rendering::RenderView& view) -> std::expected<std::uint64_t, Error>;
    [[nodiscard]] auto abortFrame(std::size_t slotIndex, std::uint32_t imageIndex, const Error& cause)
        -> std::expected<std::uint64_t, Error>;
    [[nodiscard]] auto handleSubmitFailure(FrameSelection selection, const Error& cause)
        -> std::expected<std::uint64_t, Error>;
    [[nodiscard]] auto presentFrame(const AcquiredImage& acquired,
                                    std::uint64_t completion,
                                    panda::rendering::FrameResult& frameResult,
                                    const std::optional<std::size_t>& performanceSlot)
        -> std::expected<panda::rendering::FrameResult, Error>;
    [[nodiscard]] auto finishSuccessfulPresent(const AcquiredImage& acquired,
                                               vk::Result result,
                                               panda::rendering::FrameResult frameResult)
        -> std::expected<panda::rendering::FrameResult, Error>;
    [[nodiscard]] auto queuePresent(const SwapchainImage& image, std::uint32_t index) -> vk::Result;
    [[nodiscard]] auto recoverPresentFailure(std::uint32_t index,
                                             vk::Result result,
                                             std::uint64_t completion,
                                             panda::rendering::FrameResult frameResult)
        -> std::expected<panda::rendering::FrameResult, Error>;
    [[nodiscard]] auto finishPendingImageRecovery() -> std::expected<void, Error>;
    [[nodiscard]] auto replacePendingRenderFinishedSemaphore() -> std::expected<void, Error>;
    [[nodiscard]] auto releaseImage(std::uint32_t index) const -> std::expected<void, Error>;
    [[nodiscard]] auto abortAcquire(FrameSelection selection) -> std::expected<void, Error>;

    vk::PhysicalDevice _physicalDevice;
    vk::Instance _instance;
    const vk::raii::Device& _device;
    vk::raii::Queue _presentQueue;
    vk::SurfaceKHR _surface {};
    const panda::vulkan::WindowSurface& _window;
    std::uint32_t _queueFamily;
    std::uint32_t _presentQueueFamily;
    SwapchainMaintenance _maintenance;
    EngineOptions::PresentationMode _requestedPresentationMode;
    EngineOptions::PresentationMode _lastPresentationMode;
    api_detail::SubmissionQueue& _submissions;
    api_detail::PerformanceManagerImpl* _performance;
    std::chrono::nanoseconds _acquireDuration {};
    std::chrono::nanoseconds _imageWaitDuration {};
    std::shared_ptr<panda::rendering::TextureFilteringPreset> _textureFilteringPreset;
    std::unique_ptr<presentation::FrameExecution> _execution;
    std::array<vk::raii::Semaphore, presentation::FrameExecution::slotCount> _acquireSemaphores {
        vk::raii::Semaphore {nullptr}, vk::raii::Semaphore {nullptr}};
    std::optional<SwapchainGeneration> _generation;
    std::size_t _nextSlot {0};
    bool _recreatePending {false};
    bool _faulted {false};
    bool _acquireRetirementFailed {false};
    std::optional<PendingImageRecovery> _pendingImageRecovery;
    std::shared_ptr<presentation::GuiOverlay> _guiOverlay;
    bool _imguiPlatformInitialized {false};
    bool _imguiFrameActive {false};
};

}
