#pragma once

#include <cstdint>
#include <memory>
#include <optional>
#include <panda/Error.hpp>
#include <panda/cuda/SharedBuffer.hpp>
#include <panda/interop/ExternalBuffer.hpp>
#include <panda/interop/ExternalBufferRelease.hpp>
#include <panda/interop/ExternalMemoryHandle.hpp>
#include <panda/interop/ExternalSemaphoreHandle.hpp>

#include "CudaAdapter.hpp"
#include "CudaSessionState.hpp"

namespace panda::cuda::detail
{
class SharedCudaBufferState final
{
public:
    SharedCudaBufferState(panda::interop::ExternalBuffer buffer, std::shared_ptr<CudaSessionState> owner);
    SharedCudaBufferState(const SharedCudaBufferState&) = delete;
    auto operator=(const SharedCudaBufferState&) -> SharedCudaBufferState& = delete;
    SharedCudaBufferState(SharedCudaBufferState&&) = delete;
    auto operator=(SharedCudaBufferState&&) -> SharedCudaBufferState& = delete;
    ~SharedCudaBufferState();

    [[nodiscard]] auto getBuffer() const -> panda::resources::Buffer;
    [[nodiscard]] auto getSizeBytes() const noexcept -> std::uint64_t;
    [[nodiscard]] auto submitWork(panda::interop::ExternalBufferRelease& release, const CudaWorkCallback& work)
        -> Result<CudaWorkSubmission>;
    [[nodiscard]] auto import() -> Result<void>;

private:
    [[nodiscard]] auto validateSubmission(const panda::interop::ExternalBufferRelease& release,
                                          const CudaWorkCallback& work) const -> Result<void>;
    [[nodiscard]] auto waitForVulkan(std::uint64_t value) -> Result<void>;
    [[nodiscard]] auto signalToVulkan(std::uint64_t value) -> Result<void>;

    panda::interop::ExternalBuffer _externalBuffer;
    panda::interop::ExternalMemoryHandle _memoryHandle;
    panda::interop::ExternalSemaphoreHandle _semaphoreHandle;
    std::shared_ptr<CudaSessionState> _session;
    NativeExternalBufferResult _imported;
    std::optional<NativeExternalSemaphoreResult> _importedSemaphore;
    std::uint64_t _lastSignalValue {0};
    bool _submissionFaulted {false};
};
}
