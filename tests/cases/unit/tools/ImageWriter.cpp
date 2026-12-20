#include <gtest/gtest.h>

#include <cstdint>
#include <filesystem>
#include <limits>
#include <panda/Error.hpp>
#include <panda/image/Rgba8Image.hpp>
#include <panda/tools/image/Writer.hpp>

#include "TemporaryDirectory.hpp"

TEST(ImageWriter, RejectsInvalidPixelsAndJpegQualityBeforeOpeningOutput)
{
    const auto directory = panda::test::TemporaryDirectory {};
    const auto output = directory.getPath() / "validation.jpg";
    const auto empty = panda::image::Rgba8Image {};
    const auto malformed = panda::image::Rgba8Image {
        .extent = {1, 1},
        .rgba = {1, 2, 3}
    };
    const auto oversized = panda::image::Rgba8Image {
        .extent = {std::numeric_limits<std::uint32_t>::max(), 1},
        .rgba = {}
    };
    const auto oversizedHeight = panda::image::Rgba8Image {
        .extent = {1, std::numeric_limits<std::uint32_t>::max()},
        .rgba = {}
    };
    const auto tooManyPixels = panda::image::Rgba8Image {
        .extent = {32768, 32768},
        .rgba = {}
    };
    const auto valid = panda::image::Rgba8Image {
        .extent = {1, 1},
        .rgba = {1, 2, 3, 4}
    };

    const auto invalidRaw = panda::tools::image::writeRawRgba(empty.getView(), output);
    ASSERT_FALSE(invalidRaw);
    EXPECT_EQ(invalidRaw.error().code, panda::ErrorCode::InvalidArgument);
    const auto zeroExtent = panda::tools::image::writePng(empty.getView(), output);
    ASSERT_FALSE(zeroExtent);
    EXPECT_EQ(zeroExtent.error().code, panda::ErrorCode::InvalidArgument);
    const auto wrongByteCount = panda::tools::image::writeBmp(malformed.getView(), output);
    ASSERT_FALSE(wrongByteCount);
    EXPECT_EQ(wrongByteCount.error().code, panda::ErrorCode::InvalidArgument);
    const auto unsupportedExtent = panda::tools::image::writePng(oversized.getView(), output);
    ASSERT_FALSE(unsupportedExtent);
    EXPECT_EQ(unsupportedExtent.error().code, panda::ErrorCode::InvalidArgument);
    const auto unsupportedHeight = panda::tools::image::writePng(oversizedHeight.getView(), output);
    ASSERT_FALSE(unsupportedHeight);
    EXPECT_EQ(unsupportedHeight.error().code, panda::ErrorCode::InvalidArgument);
    const auto excessivePixelCount = panda::tools::image::writePng(tooManyPixels.getView(), output);
    ASSERT_FALSE(excessivePixelCount);
    EXPECT_EQ(excessivePixelCount.error().code, panda::ErrorCode::InvalidArgument);
    const auto invalidJpeg = panda::tools::image::writeJpeg(empty.getView(), output);
    ASSERT_FALSE(invalidJpeg);
    EXPECT_EQ(invalidJpeg.error().code, panda::ErrorCode::InvalidArgument);
    const auto lowQuality = panda::tools::image::writeJpeg(valid.getView(), output, 0);
    ASSERT_FALSE(lowQuality);
    EXPECT_EQ(lowQuality.error().code, panda::ErrorCode::InvalidArgument);
    const auto highQuality = panda::tools::image::writeJpeg(valid.getView(), output, static_cast<std::uint8_t>(101));
    ASSERT_FALSE(highQuality);
    EXPECT_EQ(highQuality.error().code, panda::ErrorCode::InvalidArgument);
    EXPECT_FALSE(std::filesystem::exists(output));
}
