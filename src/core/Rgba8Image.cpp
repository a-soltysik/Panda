#include <panda/image/Rgba8Image.hpp>

namespace panda::image
{
auto Rgba8Image::getView() const& noexcept -> Rgba8ImageView
{
    return Rgba8ImageView {.extent = extent, .rgba = rgba};
}
}
