#pragma once

#include <array>
#include <cstdint>
#include <deque>
#include <memory>
#include <optional>
#include <panda/DeviceUuid.hpp>
#include <panda/Error.hpp>
#include <panda/interop/ExternalBuffer.hpp>
#include <panda/interop/ExternalSemaphoreHandle.hpp>
#include <panda/resources/Buffer.hpp>
#include <panda/submission/CompletionPoint.hpp>
#include <string>
#include <utility>
#include <vector>

#include "VulkanHpp.hpp"
#include "resources/memory/MemoryPool.hpp"

namespace panda::core::vulkan::upload
{
class UploadManager;
}

namespace panda::detail
{
class ExternalSemaphoreResource;
class ExternalBufferOwnershipTransferCommand;
class SubmissionQueue;
class BufferResource;
enum class ExternalBufferOwnershipTransferDirection : std::uint8_t;

struct ExternalSupport
{
    std::vector<std::string> deviceExtensions;
    vk::ExternalMemoryHandleTypeFlagBits memoryHandleType;
    panda::interop::ExternalMemoryHandleType publicHandleType;
    std::optional<std::pair<vk::ExternalSemaphoreHandleTypeFlagBits, panda::interop::ExternalSemaphoreHandleType>>
        semaphoreHandleType;
};

class ExternalBufferInterop final
{
public:
    struct CreateInfo
    {
        const vk::raii::Device& device;
        core::vulkan::resources::MemoryPool& pool;
        SubmissionQueue& submissions;
        core::vulkan::upload::UploadManager& uploads;
        std::uint32_t queueFamily {};
        DeviceUuid deviceUuid {};
        ExternalSupport support;
    };

    [[nodiscard]] static auto querySupport(const vk::raii::PhysicalDevice& physicalDevice, bool required)
        -> Result<std::optional<ExternalSupport>>;

    explicit ExternalBufferInterop(CreateInfo info);
    ~ExternalBufferInterop();
    ExternalBufferInterop(const ExternalBufferInterop&) = delete;
    auto operator=(const ExternalBufferInterop&) -> ExternalBufferInterop& = delete;
    ExternalBufferInterop(ExternalBufferInterop&&) = delete;
    auto operator=(ExternalBufferInterop&&) -> ExternalBufferInterop& = delete;

    [[nodiscard]] auto supportsSemaphoreExport() const noexcept -> bool;
    [[nodiscard]] auto createBuffer(const panda::resources::BufferDesc& description)
        -> Result<panda::interop::ExternalBuffer>;
    [[nodiscard]] auto release(const panda::resources::Buffer& buffer) -> Result<std::uint64_t>;
    [[nodiscard]] auto acquire(const panda::resources::Buffer& buffer,
                               std::uint64_t waitValue,
                               std::uint64_t externalSignalValue) -> Result<panda::submission::CompletionPoint>;
    [[nodiscard]] auto drain(std::uint64_t timeoutNanoseconds) -> Result<void>;

private:
    struct HandoffBuffer
    {
        panda::resources::Buffer owner;
        std::shared_ptr<BufferResource> resource;
        std::shared_ptr<ExternalSemaphoreResource> semaphore;
    };

    [[nodiscard]] auto getHandoffBuffer(const panda::resources::Buffer& buffer) const -> Result<HandoffBuffer>;
    [[nodiscard]] auto submitHandoff(const HandoffBuffer& buffer,
                                     ExternalBufferOwnershipTransferDirection direction,
                                     std::uint64_t semaphoreValue) -> Result<std::uint64_t>;
    [[nodiscard]] auto prepareHandoff() -> Result<void>;
    [[nodiscard]] auto collectCompleted() -> Result<void>;
    [[nodiscard]] auto collectPending() -> Result<void>;
    [[nodiscard]] auto createBufferWithMemory(const panda::resources::BufferDesc& description)
        -> Result<panda::interop::ExternalBuffer>;
    [[nodiscard]] auto createSemaphoreResource()
        -> Result<std::pair<panda::interop::ExternalSemaphoreHandle, std::shared_ptr<ExternalSemaphoreResource>>>;
    [[nodiscard]] auto exportMemoryHandle(vk::DeviceMemory memory) const -> Result<std::intptr_t>;
    [[nodiscard]] auto exportSemaphoreHandle(vk::Semaphore semaphore,
                                             vk::ExternalSemaphoreHandleTypeFlagBits handleType) const
        -> Result<std::intptr_t>;

    const vk::raii::Device& _device;
    core::vulkan::resources::MemoryPool& _pool;
    SubmissionQueue& _submissions;
    core::vulkan::upload::UploadManager& _uploads;
    std::uint32_t _queueFamily;
    ExternalSupport _support;
    DeviceUuid _deviceUuid {};
    std::deque<std::pair<std::uint64_t, std::unique_ptr<ExternalBufferOwnershipTransferCommand>>> _pending;
};
}
