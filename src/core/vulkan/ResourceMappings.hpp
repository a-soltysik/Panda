#pragma once

#include <panda/Error.hpp>
#include <panda/resources/Buffer.hpp>
#include <panda/resources/PixelFormat.hpp>
#include <panda/resources/Texture.hpp>

#include "VulkanHpp.hpp"

namespace panda::detail
{
[[nodiscard]] auto mapPixelFormat(panda::resources::PixelFormat format) -> Result<vk::Format>;
[[nodiscard]] auto mapBufferUsage(panda::resources::BufferUsage usage) -> Result<vk::BufferUsageFlags>;
[[nodiscard]] auto mapTextureUsage(panda::resources::TextureUsage usage) -> Result<vk::ImageUsageFlags>;
}
