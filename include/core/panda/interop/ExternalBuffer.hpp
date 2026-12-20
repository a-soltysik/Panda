#pragma once

/// @file
/// Vulkan buffer and platform handle exported for another GPU API.

#include <cstdint>
#include <panda/DeviceUuid.hpp>
#include <panda/Error.hpp>
#include <panda/interop/ExternalMemoryHandle.hpp>
#include <panda/interop/ExternalSemaphoreHandle.hpp>
#include <panda/resources/Buffer.hpp>

namespace panda::detail
{
class ExternalBufferInterop;
}

namespace panda::interop
{
/// @brief Move-only Vulkan buffer plus exported allocation and optional semaphore handles.
/// The memory handle identifies the dedicated allocation. A semaphore handle, when
/// present, identifies a timeline semaphore but does not itself order buffer access.
/// Taking either OS handle does not invalidate the Vulkan buffer.
class ExternalBuffer final
{
public:
    ExternalBuffer();
    ExternalBuffer(const ExternalBuffer&) = delete;
    auto operator=(const ExternalBuffer&) -> ExternalBuffer& = delete;
    /// @brief Transfers ownership of the buffer and its exported handle.
    ExternalBuffer(ExternalBuffer&& other) noexcept;
    /// @brief Releases the current buffer and handle, then takes ownership from other.
    auto operator=(ExternalBuffer&& other) noexcept -> ExternalBuffer&;
    ~ExternalBuffer();

    /// @brief Returns an owning Vulkan buffer handle.
    [[nodiscard]] auto getBuffer() const -> resources::Buffer;
    /// @brief Borrows the exported platform allocation handle.
    [[nodiscard]] auto getMemoryHandle() const noexcept -> const ExternalMemoryHandle&;
    /// @brief Transfers ownership of the exported platform allocation handle.
    [[nodiscard]] auto takeMemoryHandle() noexcept -> ExternalMemoryHandle;
    /// @brief Borrows the paired timeline semaphore handle, or an invalid handle when unsupported.
    [[nodiscard]] auto getSemaphoreHandle() const noexcept -> const ExternalSemaphoreHandle&;
    /// @brief Transfers ownership of the paired timeline semaphore handle.
    [[nodiscard]] auto takeSemaphoreHandle() noexcept -> ExternalSemaphoreHandle;
    /// @brief Reports whether this buffer has a paired timeline semaphore for GPU handoff.
    [[nodiscard]] auto hasSemaphore() const noexcept -> bool;
    /// @brief Returns the logical buffer size.
    [[nodiscard]] auto getSizeBytes() const noexcept -> std::uint64_t;
    /// @brief Returns the dedicated allocation size required by external import.
    [[nodiscard]] auto getAllocationSize() const noexcept -> std::uint64_t;
    /// @brief Returns the identity of the Vulkan device that owns this allocation.
    [[nodiscard]] auto getDeviceUuid() const noexcept -> const DeviceUuid&;
    /// @brief Reports whether this object owns a Vulkan buffer.
    [[nodiscard]] auto isValid() const noexcept -> bool;

private:
    friend class panda::detail::ExternalBufferInterop;

    resources::Buffer _buffer;
    ExternalMemoryHandle _handle;
    ExternalSemaphoreHandle _semaphoreHandle;
    std::uint64_t _allocationSize {0};
    DeviceUuid _deviceUuid {};
};
}
