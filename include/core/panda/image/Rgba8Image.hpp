#pragma once

/// @file
/// Owned RGBA8 pixels and borrowed views for tightly packed CPU images.

#include <cstdint>
#include <glm/vec2.hpp>
#include <span>
#include <vector>

namespace panda::image
{
/// @brief Borrowed, tightly packed RGBA8 pixels with top-to-bottom rows.
/// RGB bytes are sRGB encoded and alpha bytes are linear UNORM. The pixel span must remain valid while the view is used.
struct Rgba8ImageView
{
    /// Pixel extent; x is width and y is height.
    glm::uvec2 extent;
    /// Borrowed RGBA bytes, with no padding between rows.
    std::span<const std::uint8_t> rgba;
};

/// @brief Owns tightly packed RGBA8 pixels with top-to-bottom rows.
/// RGB bytes are sRGB encoded and alpha bytes are linear UNORM.
struct Rgba8Image
{
    /// Pixel extent; x is width and y is height.
    glm::uvec2 extent;  // NOLINT(misc-non-private-member-variables-in-classes): preserve aggregate value fields.
    /// RGBA bytes, with no padding between rows.
    std::vector<std::uint8_t>
        rgba;  // NOLINT(misc-non-private-member-variables-in-classes): preserve aggregate value fields.

    /// @brief Borrows this image's pixels.
    /// @return A view valid only while this image remains alive and its pixel storage is not changed.
    [[nodiscard]] auto getView() const& noexcept -> Rgba8ImageView;
};
}
