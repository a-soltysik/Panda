#pragma once

/// @file
/// CPU image file encoding for completed offscreen readbacks.

#include <cstdint>
#include <filesystem>
#include <panda/Error.hpp>
#include <panda/image/Rgba8Image.hpp>

namespace panda::tools::image
{
/// @brief Default JPEG compression quality used by writeJpeg.
inline constexpr auto defaultJpegQuality = std::uint8_t {90};

/// @brief Writes the readback's top-to-bottom RGBA bytes without a header or metadata.
/// @param image Borrowed RGBA8 pixels; its extent must be stored separately if needed to read the file.
/// @param path Destination path; the parent directory must already exist.
/// @return Success or invalid image data or filesystem failure.
[[nodiscard]] auto writeRawRgba(const panda::image::Rgba8ImageView& image, const std::filesystem::path& path)
    -> Result<void>;

/// @brief Writes top-to-bottom RGBA pixels to a PNG file without changing their channels.
/// @param image Borrowed RGBA8 pixels; RGB bytes are sRGB encoded and alpha is linear UNORM.
/// @param path Destination path; the parent directory must already exist.
/// @return Success or invalid image data, encoder allocation, or filesystem failure.
[[nodiscard]] auto writePng(const panda::image::Rgba8ImageView& image, const std::filesystem::path& path)
    -> Result<void>;

/// @brief Writes an uncompressed 24-bit BMP, compositing alpha over black in linear color.
/// @param image Borrowed RGBA8 pixels; RGB bytes are sRGB encoded and alpha is linear UNORM.
/// @param path Destination path; the parent directory must already exist.
/// @return Success or invalid image data, encoder allocation, or filesystem failure.
[[nodiscard]] auto writeBmp(const panda::image::Rgba8ImageView& image, const std::filesystem::path& path)
    -> Result<void>;

/// @brief Writes a JPEG after compositing alpha over black in linear color.
/// @param image Borrowed RGBA8 pixels; RGB bytes are sRGB encoded and alpha is linear UNORM.
/// @param path Destination path; the parent directory must already exist.
/// @param quality Compression quality from 1 (lowest) to 100 (highest), defaulting to 90.
/// @return Success or invalid image data/quality, encoder allocation, or filesystem failure.
[[nodiscard]] auto writeJpeg(const panda::image::Rgba8ImageView& image,
                             const std::filesystem::path& path,
                             std::uint8_t quality = defaultJpegQuality) -> Result<void>;

}
