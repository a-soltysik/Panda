#pragma once

#include <panda/EngineOptions.hpp>
#include <panda/Error.hpp>
#include <panda/vulkan/WindowSurface.hpp>

#include "EngineCreateInfo.hpp"

namespace panda::core::vulkan::engine
{
[[nodiscard]] auto createResources(const panda::vulkan::WindowSurface* surface, const EngineOptions& options)
    -> Result<EngineCreateInfo>;
}
