#pragma once

#include <cstdint>
#include <panda/Error.hpp>
#include <panda/rendering/RenderView.hpp>

#include "resources/memory/MemoryPool.hpp"

namespace panda::core::vulkan::renderer
{
[[nodiscard]] auto validateRenderViewData(const panda::rendering::RenderView& view) -> Result<void>;
[[nodiscard]] auto validateRenderViewLightCount(const panda::rendering::RenderView& view, std::uint32_t maxLights)
    -> Result<void>;
[[nodiscard]] auto validateRenderViewMeshes(const panda::rendering::RenderView& view, const resources::MemoryPool& pool)
    -> Result<void>;
[[nodiscard]] auto validateRenderViewTextures(const panda::rendering::RenderView& view) -> Result<void>;
[[nodiscard]] auto validateRenderView(const panda::rendering::RenderView& view,
                                      std::uint32_t maxLights,
                                      const resources::MemoryPool& pool) -> Result<void>;
}
