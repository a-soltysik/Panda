#pragma once

/// @file
/// Move-only token for one external-buffer ownership cycle.

#include <panda/interop/ExternalTimelineValue.hpp>
#include <panda/resources/Buffer.hpp>

namespace panda::interop
{
class ExternalBufferManager;
}

namespace panda::cuda::detail
{
class SharedCudaBufferState;
}

namespace panda::interop
{
/// @brief Move-only identity and timeline values for one external-buffer release.
/// The token retains its Buffer until a Vulkan acquire is accepted. An adapter must
/// queue the external signal at getSignalValue() before passing it to acquire.
class ExternalBufferRelease final
{
public:
    /// @brief Creates an empty token; handoff operations reject it.
    ExternalBufferRelease();
    ExternalBufferRelease(const ExternalBufferRelease&) = delete;
    auto operator=(const ExternalBufferRelease&) -> ExternalBufferRelease& = delete;
    /// @brief Transfers the retained buffer and values, leaving `other` empty.
    /// @param other Token whose cycle is transferred.
    ExternalBufferRelease(ExternalBufferRelease&& other) noexcept;
    /// @brief Replaces this token and transfers the cycle from `other`.
    /// @param other Token whose cycle is transferred.
    /// @return This token.
    auto operator=(ExternalBufferRelease&& other) noexcept -> ExternalBufferRelease&;
    /// @brief Releases the retained Buffer without submitting GPU work.
    ~ExternalBufferRelease();

    /// @brief Returns the external timeline value signaled by Vulkan for this release.
    [[nodiscard]] auto getWaitValue() const noexcept -> ExternalTimelineValue;
    /// @brief Returns the next timeline value the external adapter must signal.
    [[nodiscard]] auto getSignalValue() const noexcept -> ExternalTimelineValue;

private:
    friend class ExternalBufferManager;
    friend class panda::cuda::detail::SharedCudaBufferState;

    ExternalBufferRelease(resources::Buffer buffer, ExternalTimelineValue waitValue, ExternalTimelineValue signalValue);
    [[nodiscard]] auto getBuffer() const noexcept -> const resources::Buffer&;
    [[nodiscard]] auto isFaulted() const noexcept -> bool;
    [[nodiscard]] auto isFor(const resources::Buffer& buffer) const noexcept -> bool;
    void markFaulted() noexcept;
    void consume() noexcept;

    resources::Buffer _buffer;
    ExternalTimelineValue _waitValue {0};
    ExternalTimelineValue _signalValue {0};
    bool _faulted {false};
};
}
