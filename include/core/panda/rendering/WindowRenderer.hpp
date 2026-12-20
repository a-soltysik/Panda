#pragma once

/// @file
/// Engine-owned renderer for a window surface.

#include <cstddef>
#include <cstdint>
#include <optional>
#include <panda/EngineOptions.hpp>
#include <panda/Error.hpp>                      // IWYU pragma: export
#include <panda/rendering/FrameResult.hpp>      // IWYU pragma: export
#include <panda/rendering/OffscreenTarget.hpp>  // IWYU pragma: export
#include <panda/rendering/RenderFrame.hpp>      // IWYU pragma: export
#include <panda/rendering/RenderView.hpp>       // IWYU pragma: export
#include <vector>

struct ImGuiContext;

namespace panda
{
class Engine;
}

namespace panda::core::vulkan
{
class WindowPresentation;
struct CaptureFrameRequest;
}

namespace panda::core::vulkan::presentation
{
class OffscreenRenderBackend;
}

namespace panda::core::vulkan::resources
{
class MemoryPool;
}

namespace panda::core::vulkan::upload
{
class UploadManager;
}

namespace panda::detail
{
class EngineImpl;
class PerformanceManagerImpl;
}

namespace panda::rendering
{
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
    [[nodiscard]] auto requestPresentationMode(EngineOptions::PresentationMode mode) const -> Result<void>;

private:
    friend class ::panda::Engine;
    friend class panda::detail::EngineImpl;
    friend class RenderFrame;

    struct Dependencies final
    {
        panda::core::vulkan::WindowPresentation& presentation;
        panda::core::vulkan::presentation::OffscreenRenderBackend& rendering;
        panda::core::vulkan::resources::MemoryPool& pool;
        panda::core::vulkan::upload::UploadManager& uploads;
        bool& frameActive;
        panda::detail::PerformanceManagerImpl* performance;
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
    [[nodiscard]] auto captureWithUploads(panda::core::vulkan::CaptureFrameRequest request) const
        -> Result<FrameResult>;

    panda::core::vulkan::WindowPresentation& _presentation;
    panda::core::vulkan::presentation::OffscreenRenderBackend& _rendering;
    panda::core::vulkan::resources::MemoryPool& _pool;
    panda::core::vulkan::upload::UploadManager& _uploads;
    bool& _frameActive;
    panda::detail::PerformanceManagerImpl* _performance;
    std::uint32_t _maxLights;
};
}
