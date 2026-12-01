#pragma once

#include <assimp/texture.h>

#include <cstddef>
#include <cstdint>
#include <panda/base/Error.hpp>
#include <span>
#include <vector>

#include "AssetIo.hpp"

namespace panda::import::detail
{
struct DecodedImage
{
    std::uint32_t width {0};
    std::uint32_t height {0};
    std::vector<std::byte> rgba;
};

struct DecodedHdrImage
{
    std::uint32_t width {0};
    std::uint32_t height {0};
    std::vector<float> rgb;
};

[[nodiscard]] auto readImageBytes(const AssetIo& filesystem, const char* path) -> Result<std::vector<std::byte>>;
[[nodiscard]] auto decodeImage(std::span<const std::byte> bytes) -> Result<DecodedImage>;
[[nodiscard]] auto decodeHdrImage(std::span<const std::byte> bytes) -> Result<DecodedHdrImage>;
[[nodiscard]] auto decodeEmbeddedImage(const aiTexture& texture) -> Result<DecodedImage>;
}
