#include <imgui.h>

#include <expected>
#include <panda/base/Error.hpp>
#include <panda/rendering/OffscreenRenderer.hpp>
#include <panda/rendering/RenderFrame.hpp>
#include <panda/rendering/WindowRenderer.hpp>
#include <utility>

namespace panda
{
RenderFrame::RenderFrame(const WindowRenderer* renderer, ImGuiContext* context, bool imguiActive) noexcept
    : _windowRenderer {renderer},
      _context {context},
      _imguiActive {imguiActive}
{
}

RenderFrame::RenderFrame(const OffscreenRenderer* renderer,
                         OffscreenTarget target,
                         ImGuiContext* context,
                         bool imguiActive) noexcept
    : _offscreenRenderer {renderer},
      _target {std::move(target)},
      _context {context},
      _imguiActive {imguiActive}
{
}

RenderFrame::RenderFrame(RenderFrame&& other) noexcept
    : _windowRenderer {std::exchange(other._windowRenderer, nullptr)},
      _offscreenRenderer {std::exchange(other._offscreenRenderer, nullptr)},
      _target {std::move(other._target)},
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

auto RenderFrame::getImGuiContext() const noexcept -> ImGuiContext*
{
    return _context;
}

auto RenderFrame::render(const RenderView& view) -> Result<FrameResult>
{
    if ((_windowRenderer == nullptr && _offscreenRenderer == nullptr) || _renderAttempted)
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
    auto result = _windowRenderer != nullptr ? _windowRenderer->renderFrame(view)
                                             : _offscreenRenderer->renderFrame(view, _target);
    if (_uiFinished)
    {
        discardDrawData();
    }
    return result;
}

void RenderFrame::discard() noexcept
{
    if (_windowRenderer == nullptr && _offscreenRenderer == nullptr)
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
}
