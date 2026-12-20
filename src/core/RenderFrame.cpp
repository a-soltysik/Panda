#include <imgui.h>

#include <expected>
#include <functional>
#include <optional>
#include <panda/Error.hpp>
#include <panda/diagnostics/Assert.hpp>
#include <panda/rendering/OffscreenRenderer.hpp>
#include <panda/rendering/RenderFrame.hpp>
#include <panda/rendering/WindowRenderer.hpp>
#include <utility>

namespace panda::rendering
{
RenderFrame::RenderFrame(const WindowRenderer* renderer,
                         std::optional<OffscreenTarget> target,
                         bool& frameActive,
                         ImGuiContext* context) noexcept
    : _windowRenderer {renderer},
      _target {std::move(target)},
      _frameActive {std::ref(frameActive)},
      _context {context},
      _imguiActive {context != nullptr}
{
}

RenderFrame::RenderFrame(const OffscreenRenderer* renderer,
                         OffscreenTarget target,
                         bool& frameActive,
                         ImGuiContext* context) noexcept
    : _offscreenRenderer {renderer},
      _target {std::move(target)},
      _frameActive {std::ref(frameActive)},
      _context {context},
      _imguiActive {context != nullptr}
{
}

RenderFrame::RenderFrame(RenderFrame&& other) noexcept
    : _windowRenderer {std::exchange(other._windowRenderer, nullptr)},
      _offscreenRenderer {std::exchange(other._offscreenRenderer, nullptr)},
      _target {std::move(other._target)},
      _frameActive {std::exchange(other._frameActive, std::nullopt)},
      _context {std::exchange(other._context, nullptr)},
      _imguiActive {std::exchange(other._imguiActive, false)},
      _uiFinished {std::exchange(other._uiFinished, false)},
      _renderAttempted {std::exchange(other._renderAttempted, false)}
{
}

RenderFrame::~RenderFrame()
{
    discard();
}

auto RenderFrame::getImGuiContext() const noexcept -> ImGuiContext&
{
    return expect(_context, "RenderFrame has no ImGui context");
}

auto RenderFrame::renderOffscreenFrame(const RenderView& view) -> Result<FrameResult>
{
    if (!_target)
    {
        return std::unexpected {makeError(ErrorCode::InvalidArgument, "Offscreen RenderFrame has no target")};
    }
    return _offscreenRenderer->renderFrame(view, *_target);
}

auto RenderFrame::render(const RenderView& view) -> Result<FrameResult>
{
    if (!_frameActive || (_windowRenderer == nullptr && _offscreenRenderer == nullptr) || _renderAttempted)
    {
        return std::unexpected {makeError(ErrorCode::InvalidArgument, "RenderFrame can render only once")};
    }
    if (_imguiActive)
    {
        const auto finished =
            _windowRenderer != nullptr ? _windowRenderer->finishImGuiFrame() : _offscreenRenderer->finishImGuiFrame();
        if (!finished)
        {
            return std::unexpected {finished.error()};
        }
        _imguiActive = false;
        _uiFinished = true;
    }
    _renderAttempted = true;
    auto result = _windowRenderer != nullptr ? _windowRenderer->renderFrame(view, _target) : renderOffscreenFrame(view);
    if (_uiFinished)
    {
        discardDrawData();
    }
    release();
    return result;
}

void RenderFrame::discard() noexcept
{
    if (!_frameActive)
    {
        return;
    }
    if (_imguiActive)
    {
        if (_windowRenderer != nullptr)
        {
            _windowRenderer->discardImGuiFrame();
        }
        else
        {
            _offscreenRenderer->discardImGuiFrame();
        }
        _imguiActive = false;
    }
    else if (_uiFinished && !_renderAttempted)
    {
        discardDrawData();
    }
    release();
}

void RenderFrame::discardDrawData() noexcept
{
    if (_windowRenderer != nullptr)
    {
        _windowRenderer->discardImGuiDrawData();
    }
    else if (_offscreenRenderer != nullptr)
    {
        _offscreenRenderer->discardImGuiDrawData();
    }
}

void RenderFrame::release() noexcept
{
    if (_frameActive)
    {
        _frameActive->get() = false;
        _frameActive.reset();
    }
    _windowRenderer = nullptr;
    _offscreenRenderer = nullptr;
    _context = nullptr;
}
}
