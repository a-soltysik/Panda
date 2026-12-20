#define STB_IMAGE_IMPLEMENTATION
#include <gtest/gtest.h>
#include <stb_image.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <ios>
#include <iterator>
#include <memory>
#include <panda/Error.hpp>
#include <panda/image/Rgba8Image.hpp>
#include <panda/tools/image/Writer.hpp>
#include <span>
#include <string>
#include <vector>

#include "TemporaryDirectory.hpp"

namespace
{
using panda::image::Rgba8Image;
using panda::tools::image::writeBmp;
using panda::tools::image::writeJpeg;
using panda::tools::image::writePng;
using panda::tools::image::writeRawRgba;
constexpr auto rgbaChannels = std::size_t {4};
constexpr auto imageSide = std::size_t {8};
constexpr auto maximumJpegQuality = std::uint8_t {100};
constexpr auto bitmapBitsPerPixelOffset = std::streamoff {28};
constexpr auto bitmap24BitsPerPixel = std::array<char, 2> {static_cast<char>(24), 0};

using ImagePixels = std::unique_ptr<stbi_uc, decltype(&stbi_image_free)>;

struct DecodedImage
{
    ImagePixels pixels {nullptr, &stbi_image_free};
    int width {};
    int height {};
};

struct RgbaPixel
{
    stbi_uc red {};
    stbi_uc green {};
    stbi_uc blue {};
    stbi_uc alpha {};
};

auto rgbaPixels(const DecodedImage& image) -> std::span<const stbi_uc>
{
    const auto pixelCount = static_cast<std::size_t>(image.width) * static_cast<std::size_t>(image.height);
    return {image.pixels.get(), pixelCount * rgbaChannels};
}

auto centerPixel(const DecodedImage& image) -> RgbaPixel
{
    const auto width = static_cast<std::size_t>(image.width);
    const auto height = static_cast<std::size_t>(image.height);
    const auto center = ((height / 2 * width) + (width / 2)) * rgbaChannels;
    auto channels = std::array<stbi_uc, rgbaChannels> {};
    std::ranges::copy(rgbaPixels(image).subspan(center, rgbaChannels), channels.begin());
    return {
        .red = channels.at(0),
        .green = channels.at(1),
        .blue = channels.at(2),
        .alpha = channels.at(3),
    };
}

auto decode(const std::filesystem::path& path) -> DecodedImage
{
    auto image = DecodedImage {};
    const auto pathText = path.string();
    image.pixels.reset(stbi_load(pathText.c_str(), &image.width, &image.height, nullptr, 4));
    return image;
}

auto translucentImage() -> Rgba8Image
{
    constexpr auto pixel = std::array<std::uint8_t, 4> {128, 64, 255, 128};
    auto image = Rgba8Image {
        .extent = {8, 8},
        .rgba = {}
    };
    image.rgba.reserve(imageSide * imageSide * pixel.size());
    for (auto index = std::size_t {}; index < imageSide * imageSide; ++index)
    {
        image.rgba.insert(image.rgba.end(), pixel.begin(), pixel.end());
    }
    return image;
}
}

TEST(ImageWriter, WritesRawPixelsWithoutAddingMetadata)
{
    const auto directory = panda::test::TemporaryDirectory {};
    const auto output = directory.getPath() / "output.rgba";
    const auto image = Rgba8Image {
        .extent = {1, 2},
        .rgba = {255, 0, 0, 0, 0, 255, 0, 128}
    };
    ASSERT_TRUE(writeRawRgba(image.getView(), output));
    auto input = std::ifstream {output, std::ios::binary};
    const auto bytes =
        std::vector<std::uint8_t> {std::istreambuf_iterator<char> {input}, std::istreambuf_iterator<char> {}};
    EXPECT_EQ(bytes, image.rgba);
}

TEST(ImageWriter, WritesTopDownRgbaPngAndPreservesAlpha)
{
    const auto directory = panda::test::TemporaryDirectory {};
    const auto output = directory.getPath() / "output.png";
    const auto image = Rgba8Image {
        .extent = {1, 2},
        .rgba = {255, 0, 0, 0, 0, 255, 0, 128}
    };
    ASSERT_TRUE(writePng(image.getView(), output));

    const auto decoded = decode(output);
    ASSERT_NE(decoded.pixels, nullptr);
    ASSERT_EQ(decoded.width, 1);
    ASSERT_EQ(decoded.height, 2);
    const auto expected = std::array<stbi_uc, 8> {255, 0, 0, 0, 0, 255, 0, 128};
    EXPECT_TRUE(std::ranges::equal(rgbaPixels(decoded).first(expected.size()), expected));
}

TEST(ImageWriter, WritesTwentyFourBitBitmapAndCompositesAlphaOverBlack)
{
    const auto directory = panda::test::TemporaryDirectory {};
    const auto output = directory.getPath() / "output.bmp";
    const auto image = translucentImage();
    ASSERT_TRUE(writeBmp(image.getView(), output));

    auto header = std::ifstream {output, std::ios::binary};
    ASSERT_TRUE(header);
    header.seekg(bitmapBitsPerPixelOffset);
    auto bitsPerPixel = std::array<char, 2> {};
    ASSERT_TRUE(header.read(bitsPerPixel.data(), static_cast<std::streamsize>(bitsPerPixel.size())));
    EXPECT_EQ(bitsPerPixel, bitmap24BitsPerPixel);

    const auto decoded = decode(output);
    ASSERT_NE(decoded.pixels, nullptr);
    ASSERT_EQ(decoded.width, 8);
    ASSERT_EQ(decoded.height, 8);
    const auto center = centerPixel(decoded);
    EXPECT_NEAR(center.red, 92, 2);
    EXPECT_NEAR(center.green, 44, 2);
    EXPECT_NEAR(center.blue, 188, 2);
    EXPECT_EQ(center.alpha, 255);
}

TEST(ImageWriter, WritesJpegWithValidatedQualityAndLinearAlphaComposite)
{
    const auto directory = panda::test::TemporaryDirectory {};
    const auto output = directory.getPath() / "output.jpg";
    const auto image = translucentImage();
    ASSERT_TRUE(writeJpeg(image.getView(), output, maximumJpegQuality));

    const auto decoded = decode(output);
    ASSERT_NE(decoded.pixels, nullptr);
    ASSERT_EQ(decoded.width, 8);
    ASSERT_EQ(decoded.height, 8);
    const auto center = centerPixel(decoded);
    EXPECT_NEAR(center.red, 92, 5);
    EXPECT_NEAR(center.green, 44, 5);
    EXPECT_NEAR(center.blue, 188, 5);
    EXPECT_EQ(center.alpha, 255);
}

TEST(ImageWriter, WritesAllFormatsFromOneBorrowedImageView)
{
    const auto directory = panda::test::TemporaryDirectory {};
    const auto image = translucentImage();
    const auto view = image.getView();
    ASSERT_TRUE(writeRawRgba(view, directory.getPath() / "output.rgba"));
    ASSERT_TRUE(writePng(view, directory.getPath() / "output.png"));
    ASSERT_TRUE(writeBmp(view, directory.getPath() / "output.bmp"));
    ASSERT_TRUE(writeJpeg(view, directory.getPath() / "output.jpg"));
}

TEST(ImageWriter, PreservesOpaqueLowSrgbValuesInBitmap)
{
    const auto directory = panda::test::TemporaryDirectory {};
    const auto output = directory.getPath() / "output.bmp";
    const auto image = Rgba8Image {
        .extent = {2, 1},
        .rgba = {1, 4, 0, 255, 128, 64, 255, 128}
    };
    ASSERT_TRUE(writeBmp(image.getView(), output));

    const auto decoded = decode(output);
    ASSERT_NE(decoded.pixels, nullptr);
    const auto firstPixel = rgbaPixels(decoded).first(rgbaChannels);
    static constexpr auto expected = std::array<stbi_uc, 4> {1, 4, 0, 255};
    EXPECT_TRUE(std::ranges::equal(firstPixel, expected));
}

TEST(ImageWriter, ReturnsFileErrorsWithoutRequiringGpuHardware)
{
    const auto directory = panda::test::TemporaryDirectory {};
    const auto output = directory.getPath() / "missing" / "image.png";
    const auto image = translucentImage();
    const auto rawResult = writeRawRgba(image.getView(), output);
    ASSERT_FALSE(rawResult);
    EXPECT_EQ(rawResult.error().code, panda::ErrorCode::BackendFailure);
    const auto pngResult = writePng(image.getView(), output);
    ASSERT_FALSE(pngResult);
    EXPECT_EQ(pngResult.error().code, panda::ErrorCode::BackendFailure);
    const auto bmpResult = writeBmp(image.getView(), output);
    ASSERT_FALSE(bmpResult);
    EXPECT_EQ(bmpResult.error().code, panda::ErrorCode::BackendFailure);
    const auto jpegResult = writeJpeg(image.getView(), output);
    ASSERT_FALSE(jpegResult);
    EXPECT_EQ(jpegResult.error().code, panda::ErrorCode::BackendFailure);
}

TEST(ImageWriter, ReturnsWriteErrorsWhenTheOutputDeviceIsFull)
{
    const auto output = std::filesystem::path {"/dev/full"};
    if (!std::filesystem::exists(output))
    {
        GTEST_SKIP() << "The full output device is unavailable on this platform";
    }

    const auto image = translucentImage();
    const auto rawResult = writeRawRgba(image.getView(), output);
    ASSERT_FALSE(rawResult);
    EXPECT_EQ(rawResult.error().code, panda::ErrorCode::BackendFailure);
    const auto pngResult = writePng(image.getView(), output);
    ASSERT_FALSE(pngResult);
    EXPECT_EQ(pngResult.error().code, panda::ErrorCode::BackendFailure);
    const auto bmpResult = writeBmp(image.getView(), output);
    ASSERT_FALSE(bmpResult);
    EXPECT_EQ(bmpResult.error().code, panda::ErrorCode::BackendFailure);
    const auto jpegResult = writeJpeg(image.getView(), output);
    ASSERT_FALSE(jpegResult);
    EXPECT_EQ(jpegResult.error().code, panda::ErrorCode::BackendFailure);
}
