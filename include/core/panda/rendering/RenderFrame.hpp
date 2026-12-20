#pragma once

/// @file
/// One window or offscreen renderer frame, with an optional Engine-owned ImGui scope.

#include <functional>
#include <optional>
#include <panda/Error.hpp>
#include <panda/rendering/FrameResult.hpp>
#include <panda/rendering/OffscreenTarget.hpp>
#include <panda/rendering/RenderView.hpp>

struct ImGuiContext;

namespace panda::rendering
{
class OffscreenRenderer;
class WindowRenderer;

/// @brief Move-only scope for one output frame.
/// Draw ImGui while the scope is alive, update application state, then call render() once.
/// Destroying an unfinished scope discards its UI and draw data.
class RenderFrame final
{
public:
    RenderFrame(const RenderFrame&) = delete;
    auto operator=(const RenderFrame&) -> RenderFrame& = delete;
    /// @brief Transfers the frame scope and its pending UI data; the source becomes inactive.
    /// @param other Frame scope to transfer from.
    RenderFrame(RenderFrame&& other) noexcept;
    auto operator=(RenderFrame&&) -> RenderFrame& = delete;
    ~RenderFrame();

    /// @brief Borrows this frame's ImGui context.
    /// Access is a fatal contract error unless ImGui is enabled; inspect
    /// Engine::getFeatures().imguiEnabled before calling.
    [[nodiscard]] auto getImGuiContext() const noexcept -> ImGuiContext&;

    /// @brief Finalizes ImGui, renders the supplied view and presents or writes the selected target.
    [[nodiscard]] auto render(const RenderView& view) -> Result<FrameResult>;

private:
    friend class OffscreenRenderer;
    friend class WindowRenderer;

    RenderFrame(const WindowRenderer* renderer,
                std::optional<OffscreenTarget> target,
                bool& frameActive,
                ImGuiContext* context) noexcept;
    RenderFrame(const OffscreenRenderer* renderer,
                OffscreenTarget target,
                bool& frameActive,
                ImGuiContext* context) noexcept;
    auto renderOffscreenFrame(const RenderView& view) -> Result<FrameResult>;
    void discard() noexcept;
    void discardDrawData() noexcept;
    void release() noexcept;

    const WindowRenderer* _windowRenderer {nullptr};
    const OffscreenRenderer* _offscreenRenderer {nullptr};
    std::optional<OffscreenTarget> _target;
    std::optional<std::reference_wrapper<bool>> _frameActive;
    ImGuiContext* _context {nullptr};
    bool _imguiActive {false};
    bool _uiFinished {false};
    bool _renderAttempted {false};
};
}
