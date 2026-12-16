// clang-format off
#include "VulkanHpp.hpp" // IWYU pragma: keep
// clang-format on

#include <cstdint>
#include <expected>
#include <functional>
#include <limits>
#include <optional>
#include <panda/base/Error.hpp>
#include <panda/interop/ExternalBuffer.hpp>
#include <panda/interop/ExternalBufferManager.hpp>
#include <panda/resources/Buffer.hpp>
#include <panda/submission/CompletionPoint.hpp>

#include "external/ExternalBufferInterop.hpp"

namespace panda
{
ExternalBufferManager::ExternalBufferManager(
    std::optional<std::reference_wrapper<detail::ExternalBufferInterop>> implementation) noexcept
    : _implementation {implementation}
{
}

auto ExternalBufferManager::createBuffer(const BufferDesc& description) const -> Result<ExternalBuffer>
{
    if (!_implementation)
    {
        return std::unexpected {makeError(ErrorCode::Unsupported, "Engine has no external-buffer support")};
    }
    return _implementation->get().createBuffer(description);
}

auto ExternalBufferManager::releaseToExternal(const Buffer& buffer) -> Result<ExternalBufferRelease>
{
    if (!_implementation)
    {
        return std::unexpected {makeError(ErrorCode::Unsupported, "Engine has no external-buffer support")};
    }
    return _implementation->get().release(buffer).transform([&](std::uint64_t waitValue) {
        return ExternalBufferRelease {buffer, ExternalTimelineValue {waitValue}, ExternalTimelineValue {waitValue + 1}};
    });
}

auto ExternalBufferManager::acquireFromExternal(ExternalBufferRelease& release) -> Result<CompletionPoint>
{
    if (!_implementation)
    {
        return std::unexpected {makeError(ErrorCode::Unsupported, "Engine has no external-buffer support")};
    }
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
    auto acquired = _implementation->get().acquire(release.getBuffer(), waitValue, signalValue);
    if (!acquired)
    {
        return std::unexpected {acquired.error()};
    }
    release.consume();
    return *acquired;
}
}
