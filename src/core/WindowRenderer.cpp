// clang-format off
#include "VulkanHpp.hpp" // IWYU pragma: keep
// clang-format on

#include <chrono>
#include <cstddef>
#include <expected>
#include <optional>
#include <panda/EngineOptions.hpp>
#include <panda/Stopwatch.hpp>
#include <panda/base/Error.hpp>
#include <panda/rendering/SampleCount.hpp>
#include <panda/rendering/WindowRenderer.hpp>
#include <utility>
#include <vector>

#include "vulkan/performance/PerformanceManagerImpl.hpp"
#include "vulkan/presentation/OffscreenRenderBackend.hpp"
#include "vulkan/presentation/WindowPresentation.hpp"
#include "vulkan/renderer/RenderViewValidation.hpp"
#include "vulkan/resources/OffscreenTargetResource.hpp"
#include "vulkan/upload/UploadManager.hpp"

namespace panda
{
namespace
{
void recordWindowCpuFrameDuration(detail::PerformanceManagerImpl* performance,
                                  const Stopwatch& stopwatch,
                                  const std::optional<std::size_t>& submittedPerformanceSlot)
{
    if (performance != nullptr && submittedPerformanceSlot)
    {
        const auto duration = stopwatch.elapsedAs<std::chrono::nanoseconds>();
        performance->recordCpuFrameDuration(*submittedPerformanceSlot, duration);
    }
}

auto validateCaptureTarget(const OffscreenTarget& target, const core::vulkan::resources::MemoryPool& pool)
    -> Result<void>
{
    const auto& targetResource = detail::OffscreenTargetResource::getResource(target);
    if (!targetResource || !targetResource->belongsTo(pool))
    {
        return std::unexpected {
            makeError(ErrorCode::InvalidArgument, "Offscreen target does not belong to this Engine")};
    }
    return {};
}

auto validateCaptureTarget(const std::optional<OffscreenTarget>& target,
                           const core::vulkan::resources::MemoryPool& pool) -> Result<void>
{
    return target ? validateCaptureTarget(*target, pool) : Result<void> {};
}
}

WindowRenderer::WindowRenderer(Dependencies dependencies) noexcept
    : _presentation {dependencies.presentation},
      _rendering {dependencies.rendering},
      _pool {dependencies.pool},
      _uploads {dependencies.uploads},
      _frameActive {dependencies.frameActive},
      _performance {dependencies.performance},
      _maxLights {dependencies.maxLights}
{
}

auto WindowRenderer::getSupportedPresentationModes() const -> Result<std::vector<EngineOptions::PresentationMode>>
{
    return _presentation.getSupportedPresentationModes();
}

auto WindowRenderer::getRequestedPresentationMode() const noexcept -> EngineOptions::PresentationMode
{
    return _presentation.getRequestedPresentationMode();
}

auto WindowRenderer::getEffectivePresentationMode() const noexcept -> std::optional<EngineOptions::PresentationMode>
{
    return _presentation.getEffectivePresentationMode();
}

auto WindowRenderer::getImGuiContext() const noexcept -> ImGuiContext*
{
    return _presentation.getImGuiContext();
}

auto WindowRenderer::beginFrame(std::optional<OffscreenTarget> capture) const -> Result<RenderFrame>
{
    if (_frameActive)
    {
        return std::unexpected {makeError(ErrorCode::ResourcesInUse, "Engine already has an open RenderFrame")};
    }
    if (const auto valid = validateCaptureTarget(capture, _pool); !valid)
    {
        return std::unexpected {valid.error()};
    }
    _frameActive = true;
    auto* const context = getImGuiContext();
    if (context != nullptr)
    {
        if (const auto begun = _presentation.beginImGuiFrame(); !begun)
        {
            _frameActive = false;
            return std::unexpected {begun.error()};
        }
    }
    return RenderFrame {this, std::move(capture), _frameActive, context};
}

auto WindowRenderer::finishImGuiFrame() const -> Result<void>
{
    return _presentation.finishImGuiFrame();
}

void WindowRenderer::discardImGuiFrame() const noexcept
{
    _presentation.discardImGuiFrame();
}

void WindowRenderer::discardImGuiDrawData() const noexcept
{
    _presentation.discardImGuiDrawData();
}

auto WindowRenderer::setPresentationMode(EngineOptions::PresentationMode mode) const -> Result<void>
{
    return _presentation.setPresentationMode(mode);
}

auto WindowRenderer::getSupportedSampleCounts() const -> Result<std::vector<SampleCount>>
{
    return _presentation.getSupportedSampleCounts();
}

auto WindowRenderer::renderFrame(const RenderView& view, const std::optional<OffscreenTarget>& capture) const
    -> Result<FrameResult>
{
    if (_presentation.isImGuiFrameActive())
    {
        return std::unexpected {makeError(ErrorCode::InvalidArgument, "Finish the ImGui phase before rendering")};
    }
    auto frameStart = Stopwatch {};
    frameStart.start();
    auto submittedPerformanceSlot = std::optional<std::size_t> {};
    if (const auto valid = validateCaptureTarget(capture, _pool); !valid)
    {
        return std::unexpected {valid.error()};
    }
    if (const auto valid = core::vulkan::renderer::validateRenderView(view, _maxLights, _pool); !valid)
    {
        return std::unexpected {valid.error()};
    }
    auto result = capture ? captureWithUploads(core::vulkan::CaptureFrameRequest {
                                .view = view,
                                .target = *capture,
                                .rendering = _rendering,
                                .submittedPerformanceSlot = submittedPerformanceSlot})
                          : renderWithUploads(view, submittedPerformanceSlot);
    recordWindowCpuFrameDuration(_performance, frameStart, submittedPerformanceSlot);
    return result;
}

auto WindowRenderer::renderWithUploads(const RenderView& view,
                                       std::optional<std::size_t>& submittedPerformanceSlot) const
    -> Result<FrameResult>
{
    return _uploads.collect().and_then([&]() -> Result<FrameResult> {
        if (const auto valid = core::vulkan::renderer::validateRenderViewTextures(view); !valid)
        {
            return std::unexpected {valid.error()};
        }
        return _presentation.render(view, submittedPerformanceSlot);
    });
}

auto WindowRenderer::captureWithUploads(core::vulkan::CaptureFrameRequest request) const -> Result<FrameResult>
{
    return _uploads.collect().and_then([&]() -> Result<FrameResult> {
        if (const auto valid = core::vulkan::renderer::validateRenderViewTextures(request.view); !valid)
        {
            return std::unexpected {valid.error()};
        }
        if (const auto initialized = request.rendering.initialize(); !initialized)
        {
            return std::unexpected {initialized.error()};
        }
        return _presentation.renderWithCapture(request);
    });
}
}
