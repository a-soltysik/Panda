// clang-format off
#include "VulkanHpp.hpp" // IWYU pragma: keep
#include <vulkan/vulkan.hpp>
// clang-format on

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <memory>
#include <optional>
#include <panda/Error.hpp>
#include <panda/Stopwatch.hpp>
#include <panda/image/Rgba8Image.hpp>
#include <panda/rendering/OffscreenRenderer.hpp>
#include <panda/rendering/ReadbackRequest.hpp>
#include <panda/submission/CompletionPoint.hpp>
#include <utility>

#include "vulkan/performance/PerformanceManagerImpl.hpp"
#include "vulkan/presentation/OffscreenRenderBackend.hpp"
#include "vulkan/renderer/RenderViewValidation.hpp"
#include "vulkan/resources/OffscreenTargetResource.hpp"
#include "vulkan/upload/UploadManager.hpp"

namespace panda::rendering
{
namespace detail
{
class ReadbackRequestImpl final
{
public:
    ReadbackRequestImpl(core::vulkan::presentation::OffscreenRenderBackend& rendering, std::uint64_t id) noexcept;
    ReadbackRequestImpl(const ReadbackRequestImpl&) = delete;
    auto operator=(const ReadbackRequestImpl&) -> ReadbackRequestImpl& = delete;
    ReadbackRequestImpl(ReadbackRequestImpl&&) = delete;
    auto operator=(ReadbackRequestImpl&&) -> ReadbackRequestImpl& = delete;
    ~ReadbackRequestImpl();
    [[nodiscard]] auto tryRead() -> Result<std::optional<panda::image::Rgba8Image>>;

private:
    core::vulkan::presentation::OffscreenRenderBackend& _rendering;
    std::uint64_t _id;
};

ReadbackRequestImpl::ReadbackRequestImpl(core::vulkan::presentation::OffscreenRenderBackend& rendering,
                                         std::uint64_t id) noexcept
    : _rendering {rendering},
      _id {id}
{
}

ReadbackRequestImpl::~ReadbackRequestImpl()
{
    _rendering.abandonReadback(_id);
}

auto ReadbackRequestImpl::tryRead() -> Result<std::optional<panda::image::Rgba8Image>>
{
    return _rendering.tryReadback(_id);
}
}

namespace
{
void recordCpuFrameDuration(panda::detail::PerformanceManagerImpl* performance,
                            const Stopwatch& stopwatch,
                            const std::optional<std::size_t>& submittedPerformanceSlot)
{
    if (performance != nullptr && submittedPerformanceSlot)
    {
        const auto duration = stopwatch.getElapsedAs<std::chrono::nanoseconds>();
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

auto OffscreenRenderer::beginFrame(const OffscreenTarget& target) const -> Result<RenderFrame>
{
    if (_frameActive)
    {
        return std::unexpected {makeError(ErrorCode::ResourcesInUse, "Engine already has an open RenderFrame")};
    }
    const auto& targetResource = panda::detail::OffscreenTargetResource::getResource(target);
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

auto OffscreenRenderer::beginReadback(const OffscreenTarget& target,
                                      panda::submission::CompletionPoint completion) const -> Result<ReadbackRequest>
{
    const auto& targetResource = panda::detail::OffscreenTargetResource::getResource(target);
    if (!targetResource || !targetResource->belongsTo(_pool) || !targetResource->isInitialized())
    {
        return std::unexpected {makeError(ErrorCode::InvalidArgument, "Offscreen target is invalid or not rendered")};
    }
    if (const auto initialized = _rendering.initialize(); !initialized)
    {
        return std::unexpected {initialized.error()};
    }
    auto ticket = _rendering.beginReadback(targetResource, completion);
    if (!ticket)
    {
        return std::unexpected {ticket.error()};
    }
    return ReadbackRequest {std::make_unique<detail::ReadbackRequestImpl>(_rendering, ticket->id), ticket->completion};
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
    const auto& targetResource = panda::detail::OffscreenTargetResource::getResource(target);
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

ReadbackRequest::ReadbackRequest(std::unique_ptr<detail::ReadbackRequestImpl> implementation,
                                 panda::submission::CompletionPoint completion)
    : _implementation {std::move(implementation)},
      _completion {completion}
{
}

ReadbackRequest::ReadbackRequest(ReadbackRequest&& other) noexcept = default;
auto ReadbackRequest::operator=(ReadbackRequest&& other) noexcept -> ReadbackRequest& = default;
ReadbackRequest::~ReadbackRequest() = default;

auto ReadbackRequest::getCompletionPoint() const -> panda::submission::CompletionPoint
{
    return _completion;
}

auto ReadbackRequest::tryRead() -> Result<std::optional<panda::image::Rgba8Image>>
{
    if (_consumed)
    {
        return std::unexpected {makeError(ErrorCode::InvalidArgument, "Readback request has already been consumed")};
    }
    auto result = _implementation->tryRead();
    if (result && *result)
    {
        _consumed = true;
        _implementation.reset();
    }
    return result;
}
}
