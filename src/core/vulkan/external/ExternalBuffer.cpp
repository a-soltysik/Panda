// clang-format off
#include "VulkanHpp.hpp" // IWYU pragma: keep
// clang-format on

#include "panda/interop/ExternalBuffer.hpp"

#include <cstdint>
#include <panda/DeviceUuid.hpp>
#include <panda/interop/ExternalMemoryHandle.hpp>
#include <panda/interop/ExternalSemaphoreHandle.hpp>
#include <panda/resources/Buffer.hpp>
#include <utility>

#include "resources/BufferResource.hpp"

namespace panda::interop
{
ExternalBuffer::ExternalBuffer() = default;

ExternalBuffer::ExternalBuffer(ExternalBuffer&& other) noexcept = default;

auto ExternalBuffer::operator=(ExternalBuffer&& other) noexcept -> ExternalBuffer& = default;

ExternalBuffer::~ExternalBuffer() = default;

auto ExternalBuffer::getBuffer() const -> panda::resources::Buffer
{
    return _buffer;
}

auto ExternalBuffer::getMemoryHandle() const noexcept -> const ExternalMemoryHandle&
{
    return _handle;
}

auto ExternalBuffer::takeMemoryHandle() noexcept -> ExternalMemoryHandle
{
    return std::move(_handle);
}

auto ExternalBuffer::getSemaphoreHandle() const noexcept -> const ExternalSemaphoreHandle&
{
    return _semaphoreHandle;
}

auto ExternalBuffer::takeSemaphoreHandle() noexcept -> ExternalSemaphoreHandle
{
    return std::move(_semaphoreHandle);
}

auto ExternalBuffer::hasSemaphore() const noexcept -> bool
{
    return _buffer.isValid() && detail::BufferResource::getResource(_buffer)->getExternalSemaphore() != nullptr;
}

auto ExternalBuffer::getSizeBytes() const noexcept -> std::uint64_t
{
    return _buffer.getSizeBytes();
}

auto ExternalBuffer::getAllocationSize() const noexcept -> std::uint64_t
{
    return _allocationSize;
}

auto ExternalBuffer::getDeviceUuid() const noexcept -> const DeviceUuid&
{
    return _deviceUuid;
}

auto ExternalBuffer::isValid() const noexcept -> bool
{
    return _buffer.isValid();
}
}
