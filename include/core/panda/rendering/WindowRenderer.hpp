#pragma once

/// @file
/// Engine-owned renderer for a window surface.

#include <cstddef>
#include <cstdint>
#include <optional>
#include <panda/EngineOptions.hpp>
#include <panda/base/Error.hpp>             // IWYU pragma: export
#include <panda/rendering/FrameResult.hpp>  // IWYU pragma: export
#include <panda/rendering/RenderFrame.hpp>  // IWYU pragma: export
#include <panda/rendering/RenderView.hpp>   // IWYU pragma: export
#include <panda/rendering/SampleCount.hpp>
#include <panda/resources/OffscreenTarget.hpp>  // IWYU pragma: export
#include <vector>

namespace panda
{
namespace core::vulkan
{
class WindowPresentation;
struct CaptureFrameRequest;

namespace presentation
{
class OffscreenRenderBackend;
}

namespace resources
{
class MemoryPool;
}

namespace upload
{
class UploadManager;
}
}

namespace detail
{
class PerformanceManagerImpl;
}

/// @brief Renders application views to the window associated with an Engine.
/// This facade is available only when Engine was created with a WindowSurface.
/// It is borrowed from that Engine and its address remains stable when Engine moves.
class WindowRenderer final
{
public:
    WindowRenderer(const WindowRenderer&) = delete;
    auto operator=(const WindowRenderer&) -> WindowRenderer& = delete;
    WindowRenderer(WindowRenderer&&) = delete;
    auto operator=(WindowRenderer&&) -> WindowRenderer& = delete;
    ~WindowRenderer() = default;

    /// @brief Queries the presentation modes Panda supports on the current surface.
    /// @return Supported modes or a surface/backend error. May allocate.
    [[nodiscard]] auto getSupportedPresentationModes() const -> Result<std::vector<EngineOptions::PresentationMode>>;

    /// @brief Returns the last accepted request, initially from EngineOptions.
    [[nodiscard]] auto getRequestedPresentationMode() const noexcept -> EngineOptions::PresentationMode;

    /// @brief Returns the current swapchain's mode, or no value while there is no swapchain.
    [[nodiscard]] auto getEffectivePresentationMode() const noexcept -> std::optional<EngineOptions::PresentationMode>;

    /// @brief Begins a window frame and optional ImGui frame, optionally capturing its scene output.
    /// @param capture Optional same-Engine RGBA8 sRGB target; captured pixels exclude the UI overlay.
    /// @return A move-only frame scope, or ResourcesInUse when this Engine already has an open frame.
    /// Destroying the scope before render discards its UI and does not acquire a swapchain image.
    [[nodiscard]] auto beginFrame(std::optional<OffscreenTarget> capture = std::nullopt) const -> Result<RenderFrame>;

    /// @brief Requests a mode for the next render call with a nonzero framebuffer.
    /// @param mode Presentation policy to validate against the current surface.
    /// @return Success if queued, Unsupported if unavailable, or a validation/backend error.
    /// A rejected request leaves the previous request intact. Applying a request may block
    /// during swapchain recreation and may fail in the render call.
    [[nodiscard]] auto setPresentationMode(EngineOptions::PresentationMode mode) const -> Result<void>;

    /// @brief Queries mesh sample counts supported for the current swapchain's color format.
    /// @return Supported counts or an error. Returns Unsupported before the first swapchain exists.
    /// For a capture frame, use the offscreen renderer's query instead.
    [[nodiscard]] auto getSupportedSampleCounts() const -> Result<std::vector<SampleCount>>;

private:
    friend class Engine;
    friend class RenderFrame;

    struct Dependencies final
    {
        core::vulkan::WindowPresentation& presentation;
        core::vulkan::presentation::OffscreenRenderBackend& rendering;
        core::vulkan::resources::MemoryPool& pool;
        core::vulkan::upload::UploadManager& uploads;
        bool& frameActive;
        detail::PerformanceManagerImpl* performance;
        std::uint32_t maxLights;
    };

    explicit WindowRenderer(Dependencies dependencies) noexcept;
    [[nodiscard]] auto renderFrame(const RenderView& view, const std::optional<OffscreenTarget>& capture) const
        -> Result<FrameResult>;
    [[nodiscard]] auto getImGuiContext() const noexcept -> ImGuiContext*;
    [[nodiscard]] auto finishImGuiFrame() const -> Result<void>;
    void discardImGuiFrame() const noexcept;
    void discardImGuiDrawData() const noexcept;
    [[nodiscard]] auto renderWithUploads(const RenderView& view,
                                         std::optional<std::size_t>& submittedPerformanceSlot) const
        -> Result<FrameResult>;
    [[nodiscard]] auto captureWithUploads(core::vulkan::CaptureFrameRequest request) const -> Result<FrameResult>;

    core::vulkan::WindowPresentation& _presentation;
    core::vulkan::presentation::OffscreenRenderBackend& _rendering;
    core::vulkan::resources::MemoryPool& _pool;
    core::vulkan::upload::UploadManager& _uploads;
    bool& _frameActive;
    detail::PerformanceManagerImpl* _performance;
    std::uint32_t _maxLights;
};
}
