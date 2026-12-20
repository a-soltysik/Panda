#pragma once

#include <cstdint>
#include <optional>
#include <panda/DeviceUuid.hpp>
#include <panda/Error.hpp>
#include <panda/interop/ExternalBuffer.hpp>
#include <panda/interop/ExternalMemoryHandle.hpp>
#include <panda/interop/ExternalSemaphoreHandle.hpp>
#include <string>
#include <string_view>

#include "CudaAdapter.hpp"

namespace panda::cuda::detail
{
using panda::interop::ExternalBuffer;
using panda::interop::ExternalMemoryHandle;
using panda::interop::ExternalSemaphoreHandle;

#ifdef __linux__
using ExternalMemoryHandleImport = panda::interop::ExternalMemoryHandle&;
#else
using ExternalMemoryHandleImport = const panda::interop::ExternalMemoryHandle&;
#endif

[[nodiscard]] auto interopError(NativeInteropStatus status,
                                std::int32_t nativeCode,
                                std::string operation,
                                std::int32_t cleanupCode = 0) -> panda::Error;

void reportCleanupFailure(std::int32_t status, std::string_view message) noexcept;

[[nodiscard]] auto validateExternalBuffer(const panda::interop::ExternalBuffer& buffer, const DeviceUuid& deviceUuid)
    -> Result<void>;

[[nodiscard]] auto importNativeBuffer(const NativeSession& nativeSession,
                                      ExternalMemoryHandleImport handle,
                                      const panda::interop::ExternalBuffer& buffer)
    -> Result<NativeExternalBufferResult>;

[[nodiscard]] auto importNativeSemaphore(const NativeSession& nativeSession,
                                         const panda::interop::ExternalSemaphoreHandle& handle)
    -> Result<std::optional<NativeExternalSemaphoreResult>>;
}
