// clang-format off
#include <panda/Error.hpp>
#include "VulkanHpp.hpp" // IWYU pragma: keep
#include <vulkan/vulkan.hpp>
// clang-format on

#include "DeviceSelection.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <expected>
#include <iterator>
#include <optional>
#include <panda/EngineOptions.hpp>
#include <panda/diagnostics/log/Logger.hpp>
#include <panda/vulkan/Error.hpp>
#include <panda/vulkan/WindowSurface.hpp>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "InstanceResources.hpp"
#include "VulkanError.hpp"

namespace panda::core::vulkan
{
using detail::enumerateVulkan;

namespace
{
auto hasExtension(const std::vector<vk::ExtensionProperties>& available, std::string_view name) -> bool
{
    return std::ranges::any_of(available, [name](const auto& extension) {
        return std::string_view {extension.extensionName.data()} == name;
    });
}

void appendUnique(std::vector<std::string>& names, std::string_view name)
{
    if (std::ranges::find(names, name) == names.end())
    {
        names.emplace_back(name);
    }
}

auto checkWindowExtensions(const std::vector<std::string>& required,
                           const std::vector<vk::ExtensionProperties>& available) -> Result<void>
{
    const auto missing = std::ranges::find_if(required, [&available](const auto& name) {
        return !hasExtension(available, name);
    });
    if (missing != required.end())
    {
        return std::unexpected {
            makeError(ErrorCode::Unsupported, "Required window instance extension is unavailable: " + *missing)};
    }
    return {};
}

auto availableInstanceExtensions() -> Result<std::vector<vk::ExtensionProperties>>
{
    const auto available =
        enumerateVulkan<vk::ExtensionProperties>([&](std::uint32_t* count, vk::ExtensionProperties* output) {
            return vk::enumerateInstanceExtensionProperties(nullptr, count, output);
        });
    if (!available)
    {
        return std::unexpected {available.error()};
    }
    return *available;
}

auto appendMaintenanceExtensions(InstanceExtensions& chosen, const std::vector<vk::ExtensionProperties>& available)
    -> Result<void>
{
    if (!hasExtension(available, vk::KHRGetSurfaceCapabilities2ExtensionName))
    {
        return std::unexpected {makeError(ErrorCode::Unsupported,
                                          "VK_KHR_get_surface_capabilities2 is required for swapchain maintenance1")};
    }
    chosen.hasKhrMaintenance = hasExtension(available, vk::KHRSurfaceMaintenance1ExtensionName);
    chosen.hasExtMaintenance = hasExtension(available, vk::EXTSurfaceMaintenance1ExtensionName);
    if (!chosen.hasKhrMaintenance && !chosen.hasExtMaintenance)
    {
        return std::unexpected {
            makeError(ErrorCode::Unsupported, "No KHR or EXT surface maintenance1 instance extension is available")};
    }
    appendUnique(chosen.names, vk::KHRGetSurfaceCapabilities2ExtensionName);
    if (chosen.hasKhrMaintenance)
    {
        appendUnique(chosen.names, vk::KHRSurfaceMaintenance1ExtensionName);
    }
    if (chosen.hasExtMaintenance)
    {
        appendUnique(chosen.names, vk::EXTSurfaceMaintenance1ExtensionName);
    }
    return {};
}

auto requiredWindowExtensions(const panda::vulkan::WindowSurface* surface) -> Result<std::vector<std::string>>
{
    if (surface == nullptr)
    {
        return std::vector<std::string> {};
    }
    auto required = Result<std::vector<std::string>> {};
    try
    {
        required = surface->getRequiredInstanceExtensions();
    }
    catch (const std::exception& exception)
    {
        return std::unexpected {makeError(ErrorCode::BackendFailure,
                                          std::string {"WindowSurface extension query threw: "} + exception.what())};
    }
    catch (...)
    {
        return std::unexpected {makeError(ErrorCode::BackendFailure, "WindowSurface extension query threw")};
    }
    if (!required)
    {
        return std::unexpected {std::move(required.error())};
    }
    if (std::ranges::find(*required, vk::KHRSurfaceExtensionName) == required->end())
    {
        return std::unexpected {makeError(ErrorCode::InvalidArgument, "WindowSurface must require VK_KHR_surface")};
    }
    return std::move(*required);
}

auto appendValidationExtension(InstanceExtensions& chosen,
                               bool enableValidation,
                               const std::vector<vk::ExtensionProperties>& available) -> Result<void>
{
    if (!enableValidation)
    {
        return {};
    }
    if (!hasExtension(available, vk::EXTDebugUtilsExtensionName))
    {
        return std::unexpected {
            makeError(ErrorCode::Unsupported, "VK_EXT_debug_utils is unavailable for validation diagnostics")};
    }
    appendUnique(chosen.names, vk::EXTDebugUtilsExtensionName);
    return {};
}

auto makeWindowInstanceExtensions(const panda::vulkan::WindowSurface* surface,
                                  std::vector<std::string> required,
                                  const std::vector<vk::ExtensionProperties>& available) -> Result<InstanceExtensions>
{
    auto chosen = InstanceExtensions {.names = std::move(required)};
    if (surface == nullptr)
    {
        return chosen;
    }
    if (const auto checked = checkWindowExtensions(chosen.names, available); !checked)
    {
        return std::unexpected {checked.error()};
    }
    if (const auto appended = appendMaintenanceExtensions(chosen, available); !appended)
    {
        return std::unexpected {appended.error()};
    }
    return chosen;
}

struct InstanceExtensionInputs
{
    std::vector<std::string> required;
    std::vector<vk::ExtensionProperties> available;
};

auto queryInstanceExtensionInputs(const panda::vulkan::WindowSurface* surface) -> Result<InstanceExtensionInputs>
{
    auto required = requiredWindowExtensions(surface);
    if (!required)
    {
        return std::unexpected {std::move(required.error())};
    }
    auto available = availableInstanceExtensions();
    if (!available)
    {
        return std::unexpected {std::move(available.error())};
    }
    return InstanceExtensionInputs {.required = std::move(*required), .available = std::move(*available)};
}

}

auto instanceExtensions(const panda::vulkan::WindowSurface* surface, bool enableValidation)
    -> Result<InstanceExtensions>
{
    if (surface == nullptr && !enableValidation)
    {
        return InstanceExtensions {};
    }
    auto inputs = queryInstanceExtensionInputs(surface);
    if (!inputs)
    {
        return std::unexpected {std::move(inputs.error())};
    }
    auto chosen = makeWindowInstanceExtensions(surface, std::move(inputs->required), inputs->available);
    if (!chosen)
    {
        return std::unexpected {chosen.error()};
    }
    if (const auto appended = appendValidationExtension(*chosen, enableValidation, inputs->available); !appended)
    {
        return std::unexpected {appended.error()};
    }
    return chosen;
}

namespace
{
auto requestedPresentMode(EngineOptions::PresentationMode requested)
    -> std::expected<std::pair<vk::PresentModeKHR, std::string_view>, Error>
{
    switch (requested)
    {
    case EngineOptions::PresentationMode::Fifo:
        return std::pair {vk::PresentModeKHR::eFifo, "FIFO"};
    case EngineOptions::PresentationMode::Mailbox:
        return std::pair {vk::PresentModeKHR::eMailbox, "MAILBOX"};
    case EngineOptions::PresentationMode::Immediate:
        return std::pair {vk::PresentModeKHR::eImmediate, "IMMEDIATE"};
    default:
        return std::unexpected {makeError(ErrorCode::InvalidArgument, "Unknown presentation mode")};
    }
}

auto querySurfacePresentModes(vk::PhysicalDevice physicalDevice, vk::SurfaceKHR surface)
    -> Result<std::vector<vk::PresentModeKHR>>
{
    return enumerateVulkan<vk::PresentModeKHR>([&](std::uint32_t* count, vk::PresentModeKHR* output) {
        return physicalDevice.getSurfacePresentModesKHR(surface, count, output);
    });
}
}

auto queryPresentationModes(vk::PhysicalDevice physicalDevice, vk::SurfaceKHR surface)
    -> Result<std::vector<EngineOptions::PresentationMode>>
{
    using Mode = EngineOptions::PresentationMode;
    const auto modes = querySurfacePresentModes(physicalDevice, surface);
    if (!modes)
    {
        return std::unexpected {modes.error()};
    }
    auto supported = std::vector<Mode> {};
    for (const auto mode : {Mode::Fifo, Mode::Mailbox, Mode::Immediate})
    {
        if (std::ranges::find(*modes, requestedPresentMode(mode)->first) != modes->end())
        {
            supported.push_back(mode);
        }
    }
    return supported;
}

auto selectPresentMode(vk::PhysicalDevice physicalDevice,
                       vk::SurfaceKHR surface,
                       EngineOptions::PresentationMode requested) -> std::expected<vk::PresentModeKHR, Error>
{
    const auto requestedMode = requestedPresentMode(requested);
    if (!requestedMode)
    {
        return std::unexpected {requestedMode.error()};
    }
    const auto modes = querySurfacePresentModes(physicalDevice, surface);
    if (!modes)
    {
        return std::unexpected {modes.error()};
    }
    if (std::ranges::find(*modes, requestedMode->first) == modes->end())
    {
        return std::unexpected {makeError(
            ErrorCode::Unsupported,
            std::string {"Surface does not support requested "} + std::string {requestedMode->second} + " mode")};
    }
    return requestedMode->first;
}

namespace
{
auto chooseMaintenance(const std::vector<vk::ExtensionProperties>& listed, const InstanceExtensions& extensions)
    -> std::optional<SwapchainMaintenance>
{
    if (extensions.hasKhrMaintenance && hasExtension(listed, vk::KHRSwapchainMaintenance1ExtensionName))
    {
        return SwapchainMaintenance::Khr;
    }
    if (extensions.hasExtMaintenance && hasExtension(listed, vk::EXTSwapchainMaintenance1ExtensionName))
    {
        return SwapchainMaintenance::Ext;
    }
    return std::nullopt;
}

auto maintenanceVariant(vk::PhysicalDevice physicalDevice, vk::SurfaceKHR surface, const InstanceExtensions& extensions)
    -> std::expected<std::optional<SwapchainMaintenance>, Error>
{
    if (!surface)
    {
        return std::optional {SwapchainMaintenance::None};
    }
    const auto listed =
        enumerateVulkan<vk::ExtensionProperties>([&](std::uint32_t* count, vk::ExtensionProperties* output) {
            return physicalDevice.enumerateDeviceExtensionProperties(nullptr, count, output);
        });
    if (!listed)
    {
        return std::unexpected {listed.error()};
    }
    if (!hasExtension(*listed, vk::KHRSwapchainExtensionName))
    {
        return std::nullopt;
    }
    return chooseMaintenance(*listed, extensions);
}

auto supportsRequiredFeatures(vk::PhysicalDevice physicalDevice, bool windowed) -> bool
{
    auto maintenance = vk::PhysicalDeviceSwapchainMaintenance1FeaturesKHR {};
    auto vulkan13 = vk::PhysicalDeviceVulkan13Features {.pNext = windowed ? &maintenance : nullptr};
    auto vulkan12 = vk::PhysicalDeviceVulkan12Features {.pNext = &vulkan13};
    auto features = vk::PhysicalDeviceFeatures2 {.pNext = &vulkan12};
    physicalDevice.getFeatures2(&features);
    return vulkan12.timelineSemaphore == vk::True && vulkan13.dynamicRendering == vk::True &&
           vulkan13.synchronization2 == vk::True && (!windowed || maintenance.swapchainMaintenance1 == vk::True);
}

auto graphicsCompute(vk::QueueFamilyProperties family) -> bool
{
    static constexpr auto required = vk::QueueFlagBits::eGraphics | vk::QueueFlagBits::eCompute;
    return family.queueCount != 0 && (family.queueFlags & required) == required;
}

auto presentSupport(vk::PhysicalDevice physicalDevice, vk::SurfaceKHR surface, std::uint32_t family)
    -> std::expected<bool, Error>
{
    const auto supported = physicalDevice.getSurfaceSupportKHR(family, surface);
    if (supported.result != vk::Result::eSuccess)
    {
        return std::unexpected {panda::vulkan::makeVulkanError(supported.result)};
    }
    return supported.value == vk::True;
}

struct QueueSelection
{
    std::uint32_t graphics;
    std::uint32_t present;
};

auto selectHeadlessQueue(const std::vector<vk::QueueFamilyProperties>& families) -> std::optional<QueueSelection>
{
    const auto selected = std::ranges::find_if(families, graphicsCompute);
    if (selected == families.end())
    {
        return std::nullopt;
    }
    const auto family = static_cast<std::uint32_t>(std::distance(families.begin(), selected));
    return QueueSelection {.graphics = family, .present = family};
}

struct QueueCandidates
{
    std::optional<std::uint32_t> graphics;
    std::optional<std::uint32_t> present;
};

struct WindowQueueProbe
{
    vk::PhysicalDevice physicalDevice;
    vk::SurfaceKHR surface;
};

auto inspectWindowQueue(WindowQueueProbe probe,
                        vk::QueueFamilyProperties family,
                        std::uint32_t index,
                        QueueCandidates& candidates) -> std::expected<bool, Error>
{
    if (family.queueCount == 0)
    {
        return false;
    }
    const auto graphics = graphicsCompute(family);
    if (graphics && !candidates.graphics)
    {
        candidates.graphics = index;
    }
    const auto supported = presentSupport(probe.physicalDevice, probe.surface, index);
    if (!supported)
    {
        return std::unexpected {supported.error()};
    }
    if (*supported && !candidates.present)
    {
        candidates.present = index;
    }
    return graphics && *supported;
}

auto selectWindowQueues(vk::PhysicalDevice physicalDevice,
                        vk::SurfaceKHR surface,
                        const std::vector<vk::QueueFamilyProperties>& families)
    -> std::expected<std::optional<QueueSelection>, Error>
{
    auto candidates = QueueCandidates {};
    for (auto index = std::size_t {0}; index < families.size(); ++index)
    {
        const auto family = static_cast<std::uint32_t>(index);
        const auto combined = inspectWindowQueue({.physicalDevice = physicalDevice, .surface = surface},
                                                 families.at(index),
                                                 family,
                                                 candidates);
        if (!combined)
        {
            return std::unexpected {combined.error()};
        }
        if (*combined)
        {
            return std::optional {
                QueueSelection {.graphics = family, .present = family}
            };
        }
    }
    if (!candidates.graphics || !candidates.present)
    {
        return std::nullopt;
    }
    return std::optional {
        QueueSelection {.graphics = *candidates.graphics, .present = *candidates.present}
    };
}

auto selectQueues(vk::PhysicalDevice physicalDevice,
                  vk::SurfaceKHR surface,
                  const std::vector<vk::QueueFamilyProperties>& families)
    -> std::expected<std::optional<QueueSelection>, Error>
{
    if (!surface)
    {
        return selectHeadlessQueue(families);
    }
    return selectWindowQueues(physicalDevice, surface, families);
}

auto supportsSurfaceFormats(vk::PhysicalDevice physicalDevice,
                            vk::SurfaceKHR surface,
                            EngineOptions::PresentationMode presentationMode) -> std::expected<bool, Error>
{
    if (!surface)
    {
        return true;
    }
    const auto formats = enumerateVulkan<vk::SurfaceFormatKHR>([&](std::uint32_t* count, vk::SurfaceFormatKHR* output) {
        return physicalDevice.getSurfaceFormatsKHR(surface, count, output);
    });
    if (!formats)
    {
        return std::unexpected {formats.error()};
    }
    const auto mode = selectPresentMode(physicalDevice, surface, presentationMode);
    if (!mode)
    {
        return std::unexpected {mode.error()};
    }
    return !formats->empty();
}

struct DeviceProfile
{
    vk::PhysicalDeviceProperties properties;
    vk::PhysicalDeviceDriverProperties driver;
    SwapchainMaintenance maintenance;
};

auto inspectDeviceProfile(vk::PhysicalDevice physicalDevice,
                          vk::SurfaceKHR surface,
                          const InstanceExtensions& extensions) -> std::expected<std::optional<DeviceProfile>, Error>
{
    auto properties = physicalDevice.getProperties();
    if (properties.apiVersion < vk::ApiVersion13)
    {
        return std::nullopt;
    }
    const auto driverProperties =
        physicalDevice.getProperties2<vk::PhysicalDeviceProperties2, vk::PhysicalDeviceDriverProperties>();
    const auto variant = maintenanceVariant(physicalDevice, surface, extensions);
    if (!variant)
    {
        return std::unexpected {variant.error()};
    }
    if (!*variant || !supportsRequiredFeatures(physicalDevice, surface != vk::SurfaceKHR {}))
    {
        return std::nullopt;
    }
    return std::optional {
        DeviceProfile {.properties = properties,
                       .driver = driverProperties.get<vk::PhysicalDeviceDriverProperties>(),
                       .maintenance = **variant}
    };
}

auto inspectPresentation(vk::PhysicalDevice physicalDevice,
                         vk::SurfaceKHR surface,
                         const std::vector<vk::QueueFamilyProperties>& queueFamilies,
                         EngineOptions::PresentationMode presentationMode)
    -> std::expected<std::optional<QueueSelection>, Error>
{
    const auto queues = selectQueues(physicalDevice, surface, queueFamilies);
    if (!queues)
    {
        return std::unexpected {queues.error()};
    }
    if (!*queues)
    {
        return std::nullopt;
    }
    const auto formats = supportsSurfaceFormats(physicalDevice, surface, presentationMode);
    if (!formats)
    {
        return std::unexpected {formats.error()};
    }
    if (!*formats)
    {
        return std::nullopt;
    }
    return **queues;
}

auto makeSelectedDevice(vk::PhysicalDevice physicalDevice,
                        const DeviceProfile& profile,
                        const QueueSelection& queues,
                        const std::vector<vk::QueueFamilyProperties>& queueFamilies) -> SelectedDevice
{
    return SelectedDevice {
        .physicalDevice = physicalDevice,
        .info = {.name = profile.properties.deviceName.data(),
                 .driverName = profile.driver.driverName.data(),
                 .driverInfo = profile.driver.driverInfo.data(),
                 .driverVersion = profile.properties.driverVersion,
                 .deviceUuid = {},
                 .apiVersion = profile.properties.apiVersion},
        .queueFamily = queues.graphics,
        .presentQueueFamily = queues.present,
        .maintenance = profile.maintenance,
        .limits = profile.properties.limits,
        .timestampValidBits = queueFamilies.at(queues.graphics).timestampValidBits,
        .timestampPeriodNanoseconds = profile.properties.limits.timestampPeriod
    };
}

auto inspectDevice(vk::PhysicalDevice physicalDevice,
                   vk::SurfaceKHR surface,
                   const InstanceExtensions& extensions,
                   EngineOptions::PresentationMode presentationMode)
    -> std::expected<std::optional<SelectedDevice>, Error>
{
    auto profile = inspectDeviceProfile(physicalDevice, surface, extensions);
    if (!profile)
    {
        return std::unexpected {profile.error()};
    }
    if (!*profile)
    {
        return std::nullopt;
    }
    const auto queueFamilies = physicalDevice.getQueueFamilyProperties();
    auto presentation = inspectPresentation(physicalDevice, surface, queueFamilies, presentationMode);
    if (!presentation)
    {
        return std::unexpected {presentation.error()};
    }
    if (!*presentation)
    {
        return std::nullopt;
    }
    return std::optional {makeSelectedDevice(physicalDevice, **profile, **presentation, queueFamilies)};
}

auto isDeviceInspectionFailureFatal(ErrorCode code) -> bool
{
    switch (code)
    {
    case ErrorCode::SurfaceLost:
    case ErrorCode::InvalidArgument:
    case ErrorCode::NotSerializable:
        return true;
    case ErrorCode::Unsupported:
    case ErrorCode::ResourceExhausted:
    case ErrorCode::ResourcesInUse:
    case ErrorCode::Timeout:
    case ErrorCode::DeviceLost:
    case ErrorCode::BackendFailure:
        return false;
    }
    return true;
}

auto handleInspectionFailure(vk::PhysicalDevice physicalDevice, Error error, std::optional<Error>& firstError)
    -> std::expected<void, Error>
{
    if (isDeviceInspectionFailureFatal(error.code))
    {
        return std::unexpected {std::move(error)};
    }
    const auto properties = physicalDevice.getProperties();
    log::warning("Skipping Vulkan physical device '{}' after inspection failed: {}",
                 properties.deviceName.data(),
                 error.message);
    if (!firstError)
    {
        firstError = std::move(error);
    }
    return {};
}

struct DeviceInspectionState
{
    vk::SurfaceKHR surface;
    EngineOptions::PresentationMode presentationMode;
    std::vector<SelectedDevice> candidates;
    std::optional<Error> firstError;
};

auto appendDeviceCandidate(vk::PhysicalDevice physicalDevice,
                           const InstanceExtensions& extensions,
                           DeviceInspectionState& state) -> std::expected<void, Error>
{
    auto inspected = inspectDevice(physicalDevice, state.surface, extensions, state.presentationMode);
    if (!inspected)
    {
        return handleInspectionFailure(physicalDevice, std::move(inspected.error()), state.firstError);
    }
    if (*inspected)
    {
        state.candidates.push_back(std::move(**inspected));
    }
    return {};
}

auto inspectDevices(const std::vector<vk::PhysicalDevice>& devices,
                    vk::SurfaceKHR surface,
                    const InstanceExtensions& extensions,
                    EngineOptions::PresentationMode presentationMode)
    -> std::expected<std::vector<SelectedDevice>, Error>
{
    auto state = DeviceInspectionState {.surface = surface,
                                        .presentationMode = presentationMode,
                                        .candidates = {},
                                        .firstError = std::nullopt};
    for (const auto physicalDevice : devices)
    {
        auto appended = appendDeviceCandidate(physicalDevice, extensions, state);
        if (!appended)
        {
            return std::unexpected {std::move(appended.error())};
        }
    }
    if (state.candidates.empty() && state.firstError)
    {
        return std::unexpected {std::move(*state.firstError)};
    }
    return std::move(state.candidates);
}

}

auto selectDevice(vk::Instance instance,
                  vk::SurfaceKHR surface,
                  const InstanceExtensions& extensions,
                  EngineOptions::PresentationMode presentationMode) -> std::expected<SelectedDevice, Error>
{
    const auto listed = enumerateVulkan<vk::PhysicalDevice>([&](std::uint32_t* count, vk::PhysicalDevice* output) {
        return instance.enumeratePhysicalDevices(count, output);
    });
    if (!listed)
    {
        return std::unexpected {listed.error()};
    }
    auto candidates = inspectDevices(*listed, surface, extensions, presentationMode);
    if (!candidates)
    {
        return std::unexpected {std::move(candidates.error())};
    }
    if (candidates->empty())
    {
        return std::unexpected {makeError(ErrorCode::Unsupported,
                                          !surface
                                              ? "No Vulkan 1.3 device supports graphics/compute, dynamic rendering, "
                                                "synchronization2 and timeline semaphores"
                                              : "No Vulkan 1.3 device supports the window surface, swapchain "
                                                "maintenance1 and required core features")};
    }
    const auto discrete = std::ranges::find_if(*candidates, [](const auto& candidate) {
        return candidate.physicalDevice.getProperties().deviceType == vk::PhysicalDeviceType::eDiscreteGpu;
    });
    return discrete != candidates->end() ? std::move(*discrete) : std::move(candidates->front());
}

}
