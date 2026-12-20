#pragma once

#include <expected>
#include <panda/EngineOptions.hpp>
#include <panda/Error.hpp>
#include <panda/vulkan/WindowSurface.hpp>

#include "InstanceResources.hpp"

namespace panda::core::vulkan::instance
{
[[nodiscard]] auto createResources(const vk::raii::Context& loader,
                                   const panda::vulkan::WindowSurface* surface,
                                   const EngineOptions& options) -> Result<InstanceResources>;
}
