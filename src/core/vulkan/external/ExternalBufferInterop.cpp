// clang-format off
#include <panda/Error.hpp>
#include "VulkanHpp.hpp" // IWYU pragma: keep
#include <vulkan/vulkan.hpp>
// clang-format on

#include "external/ExternalBufferInterop.hpp"

#include <algorithm>
#include <cstdint>
#include <expected>
#include <limits>
#include <memory>
#include <optional>
#include <panda/interop/ExternalBuffer.hpp>
#include <panda/interop/ExternalSemaphoreHandle.hpp>
#include <panda/resources/Buffer.hpp>
#include <panda/submission/CompletionPoint.hpp>
#include <panda/vulkan/Error.hpp>
#include <string_view>
#include <utility>
#include <vector>

#include "SubmissionQueue.hpp"
#include "VulkanError.hpp"
#include "external/ExternalBufferOwnershipTransferCommand.hpp"
#include "external/ExternalSemaphoreResource.hpp"
#include "panda/interop/ExternalMemoryHandle.hpp"
#include "resources/BufferResource.hpp"
#include "upload/UploadManager.hpp"

namespace panda::detail
{
namespace
{
auto hasExtension(const std::vector<vk::ExtensionProperties>& extensions, std::string_view name) -> bool
{
    return std::ranges::contains(extensions, name, [](const auto& extension) {
        return std::string_view {extension.extensionName.data()};
    });
}

auto deviceExtensions(const vk::raii::PhysicalDevice& physicalDevice) -> Result<std::vector<vk::ExtensionProperties>>
{
    const auto native = *physicalDevice;
    return core::vulkan::detail::enumerateVulkan<vk::ExtensionProperties>(
        [&](std::uint32_t* count, vk::ExtensionProperties* output) {
            return native.enumerateDeviceExtensionProperties(nullptr, count, output);
        });
}

auto unavailableExternalSupport(bool required) -> Result<std::optional<ExternalSupport>>
{
    if (required)
    {
        return std::unexpected {
            makeError(ErrorCode::Unsupported, "The selected Vulkan device cannot export external memory handles")};
    }
    return std::nullopt;
}

auto hasExportableTimelineSemaphore(const vk::raii::PhysicalDevice& physicalDevice,
                                    const std::vector<vk::ExtensionProperties>& listed,
                                    std::string_view extension,
                                    vk::ExternalSemaphoreHandleTypeFlagBits handleType) -> bool
{
    if (!hasExtension(listed, extension))
    {
        return false;
    }
    const auto timelineInfo = vk::SemaphoreTypeCreateInfo {.semaphoreType = vk::SemaphoreType::eTimeline};
    const auto info = vk::PhysicalDeviceExternalSemaphoreInfo {.pNext = &timelineInfo, .handleType = handleType};
    const auto properties = physicalDevice.getExternalSemaphoreProperties(info);
    return (properties.externalSemaphoreFeatures & vk::ExternalSemaphoreFeatureFlagBits::eExportable) &&
           (properties.compatibleHandleTypes & handleType);
}

auto queryExternalSupport(const vk::raii::PhysicalDevice& physicalDevice, bool required, ExternalSupport support)
    -> Result<std::optional<ExternalSupport>>
{
    const auto listed = deviceExtensions(physicalDevice);
    if (!listed)
    {
        return std::unexpected {listed.error()};
    }
    if (!hasExtension(*listed, support.deviceExtensions.front()))
    {
        return unavailableExternalSupport(required);
    }
#ifdef _WIN32
    static constexpr auto semaphoreExtension = std::string_view {"VK_KHR_external_semaphore_win32"};
    static constexpr auto semaphoreHandleType = vk::ExternalSemaphoreHandleTypeFlagBits::eOpaqueWin32;
    static constexpr auto publicSemaphoreHandleType = panda::interop::ExternalSemaphoreHandleType::OpaqueWin32;
#elifdef __linux__
    static constexpr auto semaphoreExtension = std::string_view {"VK_KHR_external_semaphore_fd"};
    static constexpr auto semaphoreHandleType = vk::ExternalSemaphoreHandleTypeFlagBits::eOpaqueFd;
    static constexpr auto publicSemaphoreHandleType = panda::interop::ExternalSemaphoreHandleType::OpaqueFd;
#endif
#if defined(_WIN32) || defined(__linux__)
    if (hasExportableTimelineSemaphore(physicalDevice, *listed, semaphoreExtension, semaphoreHandleType))
    {
        support.deviceExtensions.emplace_back(semaphoreExtension);
        support.semaphoreHandleType = std::pair {semaphoreHandleType, publicSemaphoreHandleType};
    }
#endif
    return std::optional {std::move(support)};
}
}

auto ExternalBufferInterop::querySupport(const vk::raii::PhysicalDevice& physicalDevice, bool required)
    -> Result<std::optional<ExternalSupport>>
{
#ifdef _WIN32
    return queryExternalSupport(
        physicalDevice,
        required,
        ExternalSupport {.deviceExtensions = {"VK_KHR_external_memory_win32"},
                         .memoryHandleType = vk::ExternalMemoryHandleTypeFlagBits::eOpaqueWin32,
                         .publicHandleType = panda::interop::ExternalMemoryHandleType::OpaqueWin32,
                         .semaphoreHandleType = std::nullopt});
#elifdef __linux__
    return queryExternalSupport(physicalDevice,
                                required,
                                ExternalSupport {.deviceExtensions = {"VK_KHR_external_memory_fd"},
                                                 .memoryHandleType = vk::ExternalMemoryHandleTypeFlagBits::eOpaqueFd,
                                                 .publicHandleType = panda::interop::ExternalMemoryHandleType::OpaqueFd,
                                                 .semaphoreHandleType = std::nullopt});
#else
    std::ignore = physicalDevice;
    return unavailableExternalSupport(required);
#endif
}

ExternalBufferInterop::ExternalBufferInterop(CreateInfo info)
    : _device {info.device},
      _pool {info.pool},
      _submissions {info.submissions},
      _uploads {info.uploads},
      _queueFamily {info.queueFamily},
      _support {std::move(info.support)},
      _deviceUuid {info.deviceUuid}
{
}

ExternalBufferInterop::~ExternalBufferInterop() = default;

auto ExternalBufferInterop::supportsSemaphoreExport() const noexcept -> bool
{
    return _support.semaphoreHandleType.has_value();
}

auto ExternalBufferInterop::createBuffer(const panda::resources::BufferDesc& description)
    -> Result<panda::interop::ExternalBuffer>
{
    auto externalBuffer = createBufferWithMemory(description);
    if (!externalBuffer)
    {
        return std::unexpected {std::move(externalBuffer.error())};
    }
    auto semaphore = createSemaphoreResource();
    if (!semaphore)
    {
        return std::unexpected {std::move(semaphore.error())};
    }
    externalBuffer->_semaphoreHandle = std::move(semaphore->first);
    BufferResource::getResource(externalBuffer->_buffer)->setExternalInterop(std::move(semaphore->second));
    return std::move(*externalBuffer);
}

auto ExternalBufferInterop::getHandoffBuffer(const panda::resources::Buffer& buffer) const -> Result<HandoffBuffer>
{
    if (!buffer.isValid())
    {
        return std::unexpected {makeError(ErrorCode::InvalidArgument, "External buffer is empty")};
    }
    const auto resource = BufferResource::getResource(buffer);
    if (!resource->belongsTo(_pool) || !resource->isExportable())
    {
        return std::unexpected {
            makeError(ErrorCode::InvalidArgument, "Buffer is not an external buffer from this Engine")};
    }
    const auto semaphore = resource->getExternalSemaphore();
    if (!semaphore)
    {
        return std::unexpected {
            makeError(ErrorCode::Unsupported, "External timeline-semaphore handoff is unavailable")};
    }
    return HandoffBuffer {.owner = buffer, .resource = resource, .semaphore = semaphore};
}

auto ExternalBufferInterop::submitHandoff(const HandoffBuffer& buffer,
                                          ExternalBufferOwnershipTransferDirection direction,
                                          std::uint64_t semaphoreValue) -> Result<std::uint64_t>
{
    if (const auto prepared = prepareHandoff(); !prepared)
    {
        return std::unexpected {prepared.error()};
    }
    if (const auto collected = collectCompleted(); !collected)
    {
        return std::unexpected {collected.error()};
    }
    auto command = ExternalBufferOwnershipTransferCommand::create(_device, buffer.owner, _queueFamily, direction);
    if (!command)
    {
        return std::unexpected {command.error()};
    }
    _pending.emplace_back(0, std::move(*command));
    const auto submitted = direction == ExternalBufferOwnershipTransferDirection::Release
                               ? _submissions.submitExternalSignal(_pending.back().second->getCommand(),
                                                                   buffer.semaphore->getNative(),
                                                                   semaphoreValue)
                               : _submissions.submitExternalWait(_pending.back().second->getCommand(),
                                                                 buffer.semaphore->getNative(),
                                                                 semaphoreValue);
    if (!submitted)
    {
        _pending.pop_back();
        return std::unexpected {submitted.error()};
    }
    _pending.back().first = *submitted;
    return *submitted;
}

auto ExternalBufferInterop::release(const panda::resources::Buffer& buffer) -> Result<std::uint64_t>
{
    auto handoff = getHandoffBuffer(buffer);
    if (!handoff)
    {
        return std::unexpected {handoff.error()};
    }
    auto& resource = *handoff->resource;
    if (resource.isExternallyOwned())
    {
        return std::unexpected {makeError(ErrorCode::InvalidArgument, "External buffer is already released")};
    }
    const auto previousValue = resource.getExternalTimelineValue();
    if (previousValue >= std::numeric_limits<std::uint64_t>::max() - 1)
    {
        return std::unexpected {makeError(ErrorCode::ResourceExhausted, "External timeline values are exhausted")};
    }
    const auto signalValue = previousValue + 1;
    if (const auto submitted = submitHandoff(*handoff, ExternalBufferOwnershipTransferDirection::Release, signalValue);
        !submitted)
    {
        return std::unexpected {submitted.error()};
    }
    resource.setExternalTimelineValue(signalValue);
    resource.setExternallyOwned(true);
    return signalValue;
}

auto ExternalBufferInterop::acquire(const panda::resources::Buffer& buffer,
                                    std::uint64_t waitValue,
                                    std::uint64_t externalSignalValue) -> Result<panda::submission::CompletionPoint>
{
    auto handoff = getHandoffBuffer(buffer);
    if (!handoff)
    {
        return std::unexpected {handoff.error()};
    }
    auto& resource = *handoff->resource;
    const auto previousValue = resource.getExternalTimelineValue();
    if (!resource.isExternallyOwned() || previousValue != waitValue ||
        waitValue == std::numeric_limits<std::uint64_t>::max() || externalSignalValue != waitValue + 1)
    {
        return std::unexpected {
            makeError(ErrorCode::InvalidArgument, "External acquire uses an unexpected timeline value")};
    }
    const auto submitted =
        submitHandoff(*handoff, ExternalBufferOwnershipTransferDirection::Acquire, externalSignalValue);
    if (!submitted)
    {
        return std::unexpected {submitted.error()};
    }
    resource.setExternalTimelineValue(externalSignalValue);
    resource.setExternallyOwned(false);
    return _submissions.getPoint(*submitted);
}

auto ExternalBufferInterop::prepareHandoff() -> Result<void>
{
    if (_uploads.hasActiveBatches())
    {
        return std::unexpected {
            makeError(ErrorCode::ResourcesInUse, "Destroy or submit upload batches before handoff")};
    }
    return _uploads.collect();
}

auto ExternalBufferInterop::collectCompleted() -> Result<void>
{
    if (_pending.empty())
    {
        return {};
    }
    return collectPending();
}

auto ExternalBufferInterop::collectPending() -> Result<void>
{
    while (!_pending.empty())
    {
        const auto completed = _submissions.poll(_submissions.getPoint(_pending.front().first));
        if (!completed)
        {
            return std::unexpected {completed.error()};
        }
        if (!*completed)
        {
            break;
        }
        _pending.pop_front();
    }
    return {};
}

auto ExternalBufferInterop::drain(std::uint64_t timeoutNanoseconds) -> Result<void>
{
    if (_pending.empty())
    {
        return {};
    }
    const auto completed = _submissions.waitValue(_pending.back().first, timeoutNanoseconds);
    if (!completed)
    {
        return std::unexpected {completed.error()};
    }
    if (*completed == panda::submission::WaitStatus::Timeout)
    {
        return std::unexpected {makeError(ErrorCode::Timeout, "External handoff completion wait timed out")};
    }
    _pending.clear();
    return {};
}

auto ExternalBufferInterop::createBufferWithMemory(const panda::resources::BufferDesc& description)
    -> Result<panda::interop::ExternalBuffer>
{
    auto resource = BufferResource::createExportable(_device, _pool, description, _support.memoryHandleType);
    if (!resource)
    {
        return std::unexpected {std::move(resource.error())};
    }
    const auto allocationSize = (*resource)->getReservedSize();
    const auto handle = exportMemoryHandle((*resource)->getNativeMemory());
    if (!handle)
    {
        return std::unexpected {handle.error()};
    }
    auto memoryHandle = panda::interop::ExternalMemoryHandle {*handle, _support.publicHandleType};
    auto externalBuffer = panda::interop::ExternalBuffer {};
    externalBuffer._buffer = panda::resources::Buffer {std::move(*resource)};
    externalBuffer._handle = std::move(memoryHandle);
    externalBuffer._allocationSize = allocationSize;
    externalBuffer._deviceUuid = _deviceUuid;
    return externalBuffer;
}

auto ExternalBufferInterop::createSemaphoreResource()
    -> Result<std::pair<panda::interop::ExternalSemaphoreHandle, std::shared_ptr<ExternalSemaphoreResource>>>
{
    const auto handleTypes = _support.semaphoreHandleType;
    if (!handleTypes)
    {
        return std::pair {panda::interop::ExternalSemaphoreHandle {}, std::shared_ptr<ExternalSemaphoreResource> {}};
    }
    const auto [nativeHandleType, publicHandleType] = *handleTypes;
    const auto exportInfo = vk::ExportSemaphoreCreateInfo {.handleTypes = nativeHandleType};
    const auto timelineInfo =
        vk::SemaphoreTypeCreateInfo {.pNext = &exportInfo, .semaphoreType = vk::SemaphoreType::eTimeline};
    const auto createInfo = vk::SemaphoreCreateInfo {.pNext = &timelineInfo};
    auto nativeSemaphore = vk::Semaphore {};
    const auto created = (*_device).createSemaphore(&createInfo, nullptr, &nativeSemaphore, *_device.getDispatcher());
    if (created != vk::Result::eSuccess)
    {
        return std::unexpected {panda::vulkan::makeVulkanError(created)};
    }
    auto semaphoreState = std::make_shared<ExternalSemaphoreResource>(vk::raii::Semaphore {_device, nativeSemaphore});
    const auto exported = exportSemaphoreHandle(nativeSemaphore, nativeHandleType);
    if (!exported)
    {
        return std::unexpected {exported.error()};
    }
    return std::pair {
        panda::interop::ExternalSemaphoreHandle {*exported, publicHandleType},
        std::move(semaphoreState)
    };
}

auto ExternalBufferInterop::exportMemoryHandle(vk::DeviceMemory memory) const -> Result<std::intptr_t>
{
#ifdef _WIN32
    const auto info = vk::MemoryGetWin32HandleInfoKHR {.memory = memory, .handleType = _support.memoryHandleType};
    void* nativeHandle {};
    const auto result =
        static_cast<vk::Device>(_device).getMemoryWin32HandleKHR(&info, &nativeHandle, *_device.getDispatcher());
#elifdef __linux__
    const auto info = vk::MemoryGetFdInfoKHR {.memory = memory, .handleType = _support.memoryHandleType};
    int nativeHandle {-1};
    const auto result = static_cast<vk::Device>(_device).getMemoryFdKHR(&info, &nativeHandle, *_device.getDispatcher());
#else
    std::ignore = memory;
    return std::unexpected {makeError(ErrorCode::Unsupported, "External memory handles are unsupported on this OS")};
#endif
#if defined(_WIN32) || defined(__linux__)
    if (result != vk::Result::eSuccess)
    {
        return std::unexpected {panda::vulkan::makeVulkanError(result)};
    }
#endif
#ifdef _WIN32
    // Vulkan returns a HANDLE here; Panda carries opaque native handles as intptr_t.
    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast, performance-no-int-to-ptr)
    return reinterpret_cast<std::intptr_t>(nativeHandle);
#elifdef __linux__
    return static_cast<std::intptr_t>(nativeHandle);
#endif
}

auto ExternalBufferInterop::exportSemaphoreHandle(vk::Semaphore semaphore,
                                                  vk::ExternalSemaphoreHandleTypeFlagBits handleType) const
    -> Result<std::intptr_t>
{
#ifdef _WIN32
    const auto info = vk::SemaphoreGetWin32HandleInfoKHR {.semaphore = semaphore, .handleType = handleType};
    const auto exported = _device.getSemaphoreWin32HandleKHR(info);
#elifdef __linux__
    const auto info = vk::SemaphoreGetFdInfoKHR {.semaphore = semaphore, .handleType = handleType};
    const auto exported = _device.getSemaphoreFdKHR(info);
#else
    std::ignore = semaphore;
    std::ignore = handleType;
    return std::unexpected {makeError(ErrorCode::Unsupported, "External semaphore handles are unsupported on this OS")};
#endif
#ifdef _WIN32
    if (exported.result != vk::Result::eSuccess)
    {
        return std::unexpected {panda::vulkan::makeVulkanError(exported.result)};
    }
    // Vulkan returns a HANDLE here; Panda carries opaque native handles as intptr_t.
    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast, performance-no-int-to-ptr)
    return reinterpret_cast<std::intptr_t>(exported.value);
#elifdef __linux__
    if (exported.result != vk::Result::eSuccess)
    {
        return std::unexpected {panda::vulkan::makeVulkanError(exported.result)};
    }
    return static_cast<std::intptr_t>(exported.value);
#endif
}
}
