#pragma once

/// @file
/// Engine-owned external-buffer creation and GPU handoff operations.

#include <cstdint>
#include <panda/Error.hpp>
#include <panda/interop/ExternalBuffer.hpp>
#include <panda/interop/ExternalBufferRelease.hpp>
#include <panda/resources/Buffer.hpp>
#include <panda/submission/CompletionPoint.hpp>

namespace panda
{
class Engine;
}

namespace panda::detail
{
class EngineImpl;
class ExternalBufferInterop;
}

namespace panda::interop
{
/// @brief Creates external buffers and queues ownership handoffs for one Engine.
/// This facade is borrowed from Engine and must not outlive it. Calls are serialized
/// with other operations on the owning Engine. Its address remains stable when Engine
/// moves, but it must not outlive the moved-to Engine.
class ExternalBufferManager final
{
public:
    ExternalBufferManager(const ExternalBufferManager&) = delete;
    auto operator=(const ExternalBufferManager&) -> ExternalBufferManager& = delete;
    ExternalBufferManager(ExternalBufferManager&&) = delete;
    auto operator=(ExternalBufferManager&&) -> ExternalBufferManager& = delete;
    ~ExternalBufferManager() noexcept = default;

    /// @brief Creates a dedicated device-local buffer with exported platform handles.
    /// @return The owning buffer, or Unsupported for a resource-specific limitation, or a creation error.
    [[nodiscard]] auto createBuffer(const resources::BufferDesc& description) const -> Result<ExternalBuffer>;

    /// @brief Releases a Buffer view to an external GPU API and signals its timeline semaphore.
    /// @param buffer An external buffer view returned by its owning adapter.
    /// Access is a fatal contract error unless external semaphore export is enabled;
    /// inspect Engine::getFeatures() first.
    /// @return A token containing the Vulkan wait value, next external signal value,
    /// and identity of this buffer cycle, or an error before submission.
    /// The queue operation does not wait on the CPU. No unsubmitted upload batch may be alive.
    [[nodiscard]] auto releaseToExternal(const resources::Buffer& buffer) -> Result<ExternalBufferRelease>;

    /// @brief Queues the external timeline wait and reacquires Vulkan ownership.
    /// @param release The unconsumed token returned by releaseToExternal for this buffer cycle.
    /// The external adapter must queue its signal at the token's signal value first.
    /// Access is a fatal contract error unless external semaphore export is enabled;
    /// inspect Engine::getFeatures() first.
    /// @return A completion point for the accepted acquire, or an error before submission.
    /// Later Vulkan queue work follows the acquire without a CPU wait.
    [[nodiscard]] auto acquireFromExternal(ExternalBufferRelease& release) -> Result<submission::CompletionPoint>;

private:
    friend class ::panda::Engine;
    friend class panda::detail::EngineImpl;
    explicit ExternalBufferManager(panda::detail::ExternalBufferInterop& implementation) noexcept;

    panda::detail::ExternalBufferInterop& _implementation;
};
}
