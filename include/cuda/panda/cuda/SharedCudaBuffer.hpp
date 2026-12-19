#pragma once

#include <driver_types.h>

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <panda/base/Error.hpp>
#include <panda/interop/ExternalBufferRelease.hpp>

namespace panda
{
class Buffer;
}

namespace panda::cuda
{
class CudaSession;

/// @brief Callable that enqueues CUDA work using a borrowed session stream and device buffer.
using CudaWorkCallback = std::function<panda::Result<void>(cudaStream_t, std::byte*, std::uint64_t)>;

/// @brief Callback result after CUDA work and its timeline signal are queued.
struct CudaWorkSubmission
{
    /// @brief Callback result or converted exception; the signal is queued even on failure.
    panda::Result<void> workResult;
};

namespace detail
{
class SharedCudaBufferState;
}

/// @brief Vulkan buffer with a retained CUDA memory import and mapped allocation.
/// The originating Engine outlives every copy. Each copy retains the CUDA session;
/// that session may outlive Engine after the last shared-buffer copy is released.
/// Available paired timeline semaphores are also imported and retained.
class SharedCudaBuffer final
{
public:
    SharedCudaBuffer();
    /// @brief Shares the imported resource retained by another handle.
    /// @param other Handle whose resource state is shared.
    SharedCudaBuffer(const SharedCudaBuffer& other);
    /// @brief Shares the imported resource retained by another handle.
    /// @param other Handle whose resource state is shared.
    /// @return This handle.
    auto operator=(const SharedCudaBuffer& other) -> SharedCudaBuffer&;
    /// @brief Transfers the resource state and leaves the source empty.
    /// @param other Handle to move from.
    SharedCudaBuffer(SharedCudaBuffer&& other) noexcept;
    /// @brief Transfers the resource state and leaves the source empty.
    /// @param other Handle to move from.
    /// @return This handle.
    auto operator=(SharedCudaBuffer&& other) noexcept -> SharedCudaBuffer&;
    ~SharedCudaBuffer();

    /// @brief Returns an owning Vulkan view, or an empty handle for an empty object.
    [[nodiscard]] auto getBuffer() const -> panda::Buffer;
    /// @brief Returns the logical buffer size in bytes, or zero for an empty object.
    [[nodiscard]] auto getSizeBytes() const noexcept -> std::uint64_t;
    /// @brief Reports whether this handle retains a shared resource.
    [[nodiscard]] auto isValid() const noexcept -> bool;

    /// @brief Enqueues application work between a Vulkan release and a CUDA signal.
    /// @param release Mutable token returned by ExternalBufferManager::releaseToExternal for this buffer cycle.
    /// @param work Callable that enqueues work on the supplied stream and device buffer.
    /// The stream and device pointer are borrowed for the callback; enqueue on that stream
    /// and do not retain the pointer beyond this buffer's lifetime. Serialize submissions
    /// for the same shared buffer and do not re-enter this operation from the callback.
    /// @return The callback result after its signal is queued, or an error
    /// if validation, the CUDA wait or the CUDA signal fails. The signal is queued even
    /// when the callback reports an error, so Vulkan ownership must still be reacquired
    /// with the same release token before handling that error. Callback exceptions
    /// are converted to `workResult` errors after queuing the signal. A failed signal
    /// marks the token faulted and prevents acquire.
    [[nodiscard]] auto submitWork(panda::ExternalBufferRelease& release, const CudaWorkCallback& work)
        -> panda::Result<CudaWorkSubmission>;

private:
    friend class CudaSession;
    explicit SharedCudaBuffer(std::shared_ptr<detail::SharedCudaBufferState> state);

    std::shared_ptr<detail::SharedCudaBufferState> _state;
};
}
