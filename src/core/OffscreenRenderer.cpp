// clang-format off
#include "VulkanHpp.hpp" // IWYU pragma: keep
#include <vulkan/vulkan.hpp>
// clang-format on

#include <chrono>
#include <cstddef>
#include <expected>
#include <optional>
#include <panda/Stopwatch.hpp>
#include <panda/base/Error.hpp>
#include <panda/rendering/OffscreenRenderer.hpp>
#include <panda/rendering/SampleCount.hpp>
#include <vector>

#include "vulkan/performance/PerformanceManagerImpl.hpp"
#include "vulkan/presentation/OffscreenRenderBackend.hpp"
#include "vulkan/renderer/RenderViewValidation.hpp"
#include "vulkan/resources/OffscreenTargetResource.hpp"
#include "vulkan/upload/UploadManager.hpp"

namespace panda
{
namespace
{
void recordCpuFrameDuration(detail::PerformanceManagerImpl* performance,
                            const Stopwatch& stopwatch,
                            const std::optional<std::size_t>& submittedPerformanceSlot)
{
    if (performance != nullptr && submittedPerformanceSlot)
    {
        const auto duration = stopwatch.elapsedAs<std::chrono::nanoseconds>();
        performance->recordCpuFrameDuration(*submittedPerformanceSlot, duration);
    }
}
}

OffscreenRenderer::OffscreenRenderer(Dependencies dependencies) noexcept
    : _rendering {dependencies.rendering},
      _pool {dependencies.pool},
      _uploads {dependencies.uploads},
      _frameActive {dependencies.frameActive},
      _performance {dependencies.performance},
      _maxLights {dependencies.maxLights}
{
}

auto OffscreenRenderer::getSupportedSampleCounts() const -> Result<std::vector<SampleCount>>
{
    return _rendering.getSupportedSampleCounts();
}

auto OffscreenRenderer::beginFrame(const OffscreenTarget& target) const -> Result<RenderFrame>
{
    if (_frameActive)
    {
        return std::unexpected {makeError(ErrorCode::ResourcesInUse, "Engine already has an open RenderFrame")};
    }
    const auto& targetResource = detail::OffscreenTargetResource::getResource(target);
    if (!targetResource || !targetResource->belongsTo(_pool))
    {
        return std::unexpected {
            makeError(ErrorCode::InvalidArgument, "Offscreen target does not belong to this Engine")};
    }
    _frameActive = true;
    auto* const context = getImGuiContext();
    if (context != nullptr)
    {
        const auto extent = target.getExtent();
        if (const auto begun = _rendering.beginImGuiFrame(vk::Extent2D {.width = extent.x, .height = extent.y}); !begun)
        {
            _frameActive = false;
            return std::unexpected {begun.error()};
        }
    }
    return RenderFrame {this, target, _frameActive, context};
}

auto OffscreenRenderer::getImGuiContext() const noexcept -> ImGuiContext*
{
    return _rendering.getImGuiContext();
}

auto OffscreenRenderer::finishImGuiFrame() const -> Result<void>
{
    return _rendering.finishImGuiFrame();
}

void OffscreenRenderer::discardImGuiFrame() const noexcept
{
    _rendering.discardImGuiFrame();
}

void OffscreenRenderer::discardImGuiDrawData() const noexcept
{
    _rendering.discardImGuiDrawData();
}

auto OffscreenRenderer::renderFrame(const RenderView& view, const OffscreenTarget& target) const -> Result<FrameResult>
{
    auto frameStart = Stopwatch {};
    frameStart.start();
    auto submittedPerformanceSlot = std::optional<std::size_t> {};
    const auto& targetResource = detail::OffscreenTargetResource::getResource(target);
    if (!targetResource || !targetResource->belongsTo(_pool))
    {
        return std::unexpected {
            makeError(ErrorCode::InvalidArgument, "Offscreen target does not belong to this Engine")};
    }
    if (const auto valid = core::vulkan::renderer::validateRenderView(view, _maxLights, _pool); !valid)
    {
        return std::unexpected {valid.error()};
    }
    auto result = renderWithUploads(view, target, submittedPerformanceSlot);
    recordCpuFrameDuration(_performance, frameStart, submittedPerformanceSlot);
    return result;
}

auto OffscreenRenderer::renderWithUploads(const RenderView& view,
                                          const OffscreenTarget& target,
                                          std::optional<std::size_t>& submittedPerformanceSlot) const
    -> Result<FrameResult>
{
    return _uploads.collect().and_then([&]() -> Result<FrameResult> {
        if (const auto valid = core::vulkan::renderer::validateRenderViewTextures(view); !valid)
        {
            return std::unexpected {valid.error()};
        }
        if (const auto initialized = _rendering.initialize(); !initialized)
        {
            return std::unexpected {initialized.error()};
        }
        return _rendering.render(view, target, submittedPerformanceSlot);
    });
}

auto OffscreenRenderer::readPixels(const OffscreenTarget& target, CompletionPoint completion) const
    -> Result<ImageReadback>
{
    const auto& targetResource = detail::OffscreenTargetResource::getResource(target);
    if (!targetResource || !targetResource->belongsTo(_pool))
    {
        return std::unexpected {
            makeError(ErrorCode::InvalidArgument, "Offscreen target does not belong to this Engine")};
    }
    if (!targetResource->isInitialized())
    {
        return std::unexpected {makeError(ErrorCode::InvalidArgument, "Offscreen target has not been rendered")};
    }
    if (const auto initialized = _rendering.initialize(); !initialized)
    {
        return std::unexpected {initialized.error()};
    }
    return _rendering.readPixels(targetResource, completion);
}
}
