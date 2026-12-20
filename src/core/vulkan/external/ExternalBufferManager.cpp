// clang-format off
#include "VulkanHpp.hpp" // IWYU pragma: keep
// clang-format on

#include <cstdint>
#include <expected>
#include <limits>
#include <panda/Error.hpp>
#include <panda/diagnostics/Assert.hpp>
#include <panda/interop/ExternalBuffer.hpp>
#include <panda/interop/ExternalBufferManager.hpp>
#include <panda/resources/Buffer.hpp>
#include <panda/submission/CompletionPoint.hpp>

#include "external/ExternalBufferInterop.hpp"

namespace panda::interop
{
ExternalBufferManager::ExternalBufferManager(detail::ExternalBufferInterop& implementation) noexcept
    : _implementation {implementation}
{
}

auto ExternalBufferManager::createBuffer(const panda::resources::BufferDesc& description) const
    -> Result<ExternalBuffer>
{
    return _implementation.createBuffer(description);
}

auto ExternalBufferManager::releaseToExternal(const panda::resources::Buffer& buffer) -> Result<ExternalBufferRelease>
{
    expect(_implementation.supportsSemaphoreExport(), "External semaphore export is not enabled for this Engine");
    return _implementation.release(buffer).transform([&](std::uint64_t waitValue) {
        return ExternalBufferRelease {buffer, ExternalTimelineValue {waitValue}, ExternalTimelineValue {waitValue + 1}};
    });
}

auto ExternalBufferManager::acquireFromExternal(ExternalBufferRelease& release)
    -> Result<panda::submission::CompletionPoint>
{
    expect(_implementation.supportsSemaphoreExport(), "External semaphore export is not enabled for this Engine");
    const auto waitValue = release.getWaitValue().getValue();
    const auto signalValue = release.getSignalValue().getValue();
    if (!release.getBuffer().isValid() || waitValue == 0 || waitValue == std::numeric_limits<std::uint64_t>::max() ||
        signalValue != waitValue + 1)
    {
        return std::unexpected {makeError(ErrorCode::InvalidArgument, "External buffer release token is invalid")};
    }
    if (release.isFaulted())
    {
        return std::unexpected {makeError(ErrorCode::BackendFailure, "External signal failed for this cycle")};
    }
    auto acquired = _implementation.acquire(release.getBuffer(), waitValue, signalValue);
    if (!acquired)
    {
        return std::unexpected {acquired.error()};
    }
    release.consume();
    return *acquired;
}
}
