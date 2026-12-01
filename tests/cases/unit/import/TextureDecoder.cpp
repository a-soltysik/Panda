#include "TextureDecoder.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <cstring>
#include <panda/base/Error.hpp>
#include <span>
#include <string_view>
#include <vector>

namespace
{
auto makeConstantHdr() -> std::vector<std::byte>
{
    static constexpr auto header = std::string_view {"#?RADIANCE\nFORMAT=32-bit_rle_rgbe\n\n-Y 2 +X 2\n"};
    static constexpr auto pixel = std::array {static_cast<std::byte>(128),
                                              static_cast<std::byte>(64),
                                              static_cast<std::byte>(32),
                                              static_cast<std::byte>(129)};
    auto bytes = std::vector<std::byte>(header.size() + (pixel.size() * 4U));
    auto encoded = std::span {bytes};
    std::memcpy(encoded.first(header.size()).data(), header.data(), header.size());
    for (auto index = std::size_t {}; index < 4U; ++index)
    {
        const auto offset = header.size() + (index * pixel.size());
        std::memcpy(encoded.subspan(offset, pixel.size()).data(), pixel.data(), pixel.size());
    }
    return bytes;
}
}

TEST(TextureDecoder, DecodesRadianceHdrToLinearRgb)
{
    static constexpr auto expected = std::array {1.00390625F, 0.50390625F, 0.25390625F};
    const auto bytes = makeConstantHdr();
    const auto decoded = panda::import::detail::decodeHdrImage(bytes);

    ASSERT_TRUE(decoded) << decoded.error().message;
    EXPECT_EQ(decoded->width, 2U);
    EXPECT_EQ(decoded->height, 2U);
    ASSERT_EQ(decoded->rgb.size(), 12U);
    for (auto pixel = std::size_t {}; pixel < 4U; ++pixel)
    {
        for (auto channel = std::size_t {}; channel < expected.size(); ++channel)
        {
            EXPECT_FLOAT_EQ(decoded->rgb.at((pixel * expected.size()) + channel), expected.at(channel));
        }
    }
}

TEST(TextureDecoder, RejectsInvalidRadianceHdrInput)
{
    const auto decoded = panda::import::detail::decodeHdrImage({});

    ASSERT_FALSE(decoded);
    EXPECT_EQ(decoded.error().code, panda::ErrorCode::InvalidArgument);
}
