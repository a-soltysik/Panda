#pragma once
#include <panda/Error.hpp>

// clang-format off
#include "VulkanHpp.hpp" // IWYU pragma: keep
#include <vulkan/vulkan.hpp>
// clang-format on

#include <cstdint>
#include <expected>
#include <panda/DeviceInfo.hpp>
#include <panda/EngineOptions.hpp>
#include <panda/vulkan/WindowSurface.hpp>
#include <string>
#include <vector>

#include "InstanceResources.hpp"

namespace panda::core::vulkan
{
enum class SwapchainMaintenance : std::uint8_t
{
    None,
    Khr,
    Ext
};

struct SelectedDevice
{
    vk::PhysicalDevice physicalDevice;
    DeviceInfo info;
    std::uint32_t queueFamily {0};
    std::uint32_t presentQueueFamily {0};
    SwapchainMaintenance maintenance {SwapchainMaintenance::None};
    vk::PhysicalDeviceLimits limits;
    std::uint32_t timestampValidBits {0};
    float timestampPeriodNanoseconds {0.0F};
};

[[nodiscard]] auto instanceExtensions(const panda::vulkan::WindowSurface* surface, bool enableValidation = false)
    -> std::expected<InstanceExtensions, Error>;

[[nodiscard]] auto selectPresentMode(vk::PhysicalDevice physicalDevice,
                                     vk::SurfaceKHR surface,
                                     EngineOptions::PresentationMode requested)
    -> std::expected<vk::PresentModeKHR, Error>;

[[nodiscard]] auto queryPresentationModes(vk::PhysicalDevice physicalDevice, vk::SurfaceKHR surface)
    -> Result<std::vector<EngineOptions::PresentationMode>>;

[[nodiscard]] auto selectDevice(vk::Instance instance,
                                vk::SurfaceKHR surface,
                                const InstanceExtensions& extensions,
                                EngineOptions::PresentationMode presentationMode =
                                    EngineOptions::PresentationMode::Fifo) -> std::expected<SelectedDevice, Error>;

}
