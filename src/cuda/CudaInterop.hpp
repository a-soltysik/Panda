#pragma once

#include <cstdint>
#include <optional>
#include <panda/DeviceUuid.hpp>
#include <panda/base/Error.hpp>
#include <panda/interop/ExternalBuffer.hpp>
#include <panda/interop/ExternalMemoryHandle.hpp>
#include <panda/interop/ExternalSemaphoreHandle.hpp>
#include <string>
#include <string_view>

#include "CudaAdapter.hpp"

namespace panda::cuda::detail
{
#ifdef __linux__
using ExternalMemoryHandleImport = ExternalMemoryHandle&;
#else
using ExternalMemoryHandleImport = const ExternalMemoryHandle&;
#endif

[[nodiscard]] auto interopError(NativeInteropStatus status,
                                std::int32_t nativeCode,
                                std::string operation,
                                std::int32_t cleanupCode = 0) -> panda::Error;

void reportCleanupFailure(std::int32_t status, std::string_view message) noexcept;

[[nodiscard]] auto validateExternalBuffer(const ExternalBuffer& buffer, const DeviceUuid& deviceUuid) -> Result<void>;

[[nodiscard]] auto importNativeBuffer(const NativeSession& nativeSession,
                                      ExternalMemoryHandleImport handle,
                                      const ExternalBuffer& buffer) -> Result<NativeExternalBufferResult>;

[[nodiscard]] auto importNativeSemaphore(const NativeSession& nativeSession, const ExternalSemaphoreHandle& handle)
    -> Result<std::optional<NativeExternalSemaphoreResult>>;
}
