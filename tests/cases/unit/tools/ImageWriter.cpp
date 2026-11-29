#include <gtest/gtest.h>

#include <cstdint>
#include <filesystem>
#include <limits>
#include <panda/base/Error.hpp>
#include <panda/resources/OffscreenTarget.hpp>
#include <panda/tools/image/Writer.hpp>

#include "TemporaryDirectory.hpp"

TEST(ImageWriter, RejectsInvalidPixelsAndJpegQualityBeforeOpeningOutput)
{
    const auto directory = panda::test::TemporaryDirectory {};
    const auto output = directory.getPath() / "validation.jpg";
    const auto empty = panda::ImageReadback {};
    const auto malformed = panda::ImageReadback {
        .extent = {1, 1},
        .rgba = {1, 2, 3}
    };
    const auto oversized = panda::ImageReadback {
        .extent = {std::numeric_limits<std::uint32_t>::max(), 1},
        .rgba = {}
    };
    const auto oversizedHeight = panda::ImageReadback {
        .extent = {1, std::numeric_limits<std::uint32_t>::max()},
        .rgba = {}
    };
    const auto tooManyPixels = panda::ImageReadback {
        .extent = {32768, 32768},
        .rgba = {}
    };
    const auto valid = panda::ImageReadback {
        .extent = {1, 1},
        .rgba = {1, 2, 3, 4}
    };

    const auto invalidRaw = panda::tools::image::writeRawRgba(empty, output);
    ASSERT_FALSE(invalidRaw);
    EXPECT_EQ(invalidRaw.error().code, panda::ErrorCode::InvalidArgument);
    const auto zeroExtent = panda::tools::image::writePng(empty, output);
    ASSERT_FALSE(zeroExtent);
    EXPECT_EQ(zeroExtent.error().code, panda::ErrorCode::InvalidArgument);
    const auto wrongByteCount = panda::tools::image::writeBmp(malformed, output);
    ASSERT_FALSE(wrongByteCount);
    EXPECT_EQ(wrongByteCount.error().code, panda::ErrorCode::InvalidArgument);
    const auto unsupportedExtent = panda::tools::image::writePng(oversized, output);
    ASSERT_FALSE(unsupportedExtent);
    EXPECT_EQ(unsupportedExtent.error().code, panda::ErrorCode::InvalidArgument);
    const auto unsupportedHeight = panda::tools::image::writePng(oversizedHeight, output);
    ASSERT_FALSE(unsupportedHeight);
    EXPECT_EQ(unsupportedHeight.error().code, panda::ErrorCode::InvalidArgument);
    const auto excessivePixelCount = panda::tools::image::writePng(tooManyPixels, output);
    ASSERT_FALSE(excessivePixelCount);
    EXPECT_EQ(excessivePixelCount.error().code, panda::ErrorCode::InvalidArgument);
    const auto invalidJpeg = panda::tools::image::writeJpeg(empty, output);
    ASSERT_FALSE(invalidJpeg);
    EXPECT_EQ(invalidJpeg.error().code, panda::ErrorCode::InvalidArgument);
    const auto lowQuality = panda::tools::image::writeJpeg(valid, output, 0);
    ASSERT_FALSE(lowQuality);
    EXPECT_EQ(lowQuality.error().code, panda::ErrorCode::InvalidArgument);
    const auto highQuality = panda::tools::image::writeJpeg(valid, output, static_cast<std::uint8_t>(101));
    ASSERT_FALSE(highQuality);
    EXPECT_EQ(highQuality.error().code, panda::ErrorCode::InvalidArgument);
    EXPECT_FALSE(std::filesystem::exists(output));
}
