#include "TextureDecoder.hpp"

#include <assimp/texture.h>

#define STB_IMAGE_STATIC
#define STBI_NO_STDIO
#define STB_IMAGE_IMPLEMENTATION
#include <stb_image.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <expected>
#include <filesystem>
#include <fstream>
#include <ios>
#include <limits>
#include <memory>
#include <panda/base/Error.hpp>
#include <span>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

#include "AssetIo.hpp"

namespace panda::import::detail
{
namespace
{
constexpr auto maxPixelComponents = std::size_t {4};
constexpr auto hdrPixelComponents = std::size_t {3};
using HdrPixelBuffer = std::unique_ptr<float, decltype(&stbi_image_free)>;

struct DecodedHdrPixels
{
    int width {};
    int height {};
    HdrPixelBuffer pixels {nullptr, stbi_image_free};
};

auto imageBytes(std::uint32_t width, std::uint32_t height) -> Result<std::size_t>
{
    if (width == 0 || height == 0 || width > std::numeric_limits<std::size_t>::max() / maxPixelComponents / height)
    {
        return std::unexpected {makeError(ErrorCode::InvalidArgument, "Imported image dimensions are invalid")};
    }
    return static_cast<std::size_t>(width) * height * maxPixelComponents;
}

auto fromUncompressed(const aiTexture& texture) -> Result<DecodedImage>
{
    const auto byteCount = imageBytes(texture.mWidth, texture.mHeight);
    if (!byteCount)
    {
        return std::unexpected {byteCount.error()};
    }
    auto image = DecodedImage {.width = texture.mWidth, .height = texture.mHeight, .rgba = {}};
    image.rgba.resize(*byteCount);
    const auto pixels = std::span {texture.pcData, *byteCount / maxPixelComponents};
    for (auto index = std::size_t {}; index < pixels.size(); ++index)
    {
        const auto& pixel = pixels[index];
        const auto offset = index * maxPixelComponents;
        image.rgba[offset] = static_cast<std::byte>(pixel.r);
        image.rgba[offset + 1U] = static_cast<std::byte>(pixel.g);
        image.rgba[offset + 2U] = static_cast<std::byte>(pixel.b);
        image.rgba[offset + 3U] = static_cast<std::byte>(pixel.a);
    }
    return image;
}

auto readEncodedImage(std::ifstream& file) -> Result<std::vector<std::byte>>
{
    file.seekg(0, std::ios::end);
    const auto size = file.tellg();
    if (size < 0 || size > std::numeric_limits<int>::max())
    {
        return std::unexpected {makeError(ErrorCode::InvalidArgument, "Image file size is invalid")};
    }
    auto bytes = std::vector<std::byte>(static_cast<std::size_t>(size));
    file.seekg(0);
    file.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    if (!file || file.gcount() != static_cast<std::streamsize>(bytes.size()))
    {
        return std::unexpected {makeError(ErrorCode::BackendFailure, "Could not read complete image")};
    }
    return bytes;
}

auto hdrChannelCount(int width, int height) -> Result<std::size_t>
{
    if (width < 2 || height < 2)
    {
        return std::unexpected {makeError(ErrorCode::InvalidArgument, "Radiance HDR image is too small")};
    }
    const auto imageWidth = static_cast<std::size_t>(width);
    const auto imageHeight = static_cast<std::size_t>(height);
    if (imageHeight > std::numeric_limits<std::size_t>::max() / imageWidth ||
        imageWidth * imageHeight > std::numeric_limits<std::size_t>::max() / hdrPixelComponents)
    {
        return std::unexpected {makeError(ErrorCode::ResourceExhausted, "Radiance HDR dimensions are too large")};
    }
    return imageWidth * imageHeight * hdrPixelComponents;
}

auto decodeHdrPixels(std::span<const std::byte> bytes) -> Result<DecodedHdrPixels>
{
    if (bytes.empty() || bytes.size() > static_cast<std::size_t>(std::numeric_limits<int>::max()))
    {
        return std::unexpected {makeError(ErrorCode::InvalidArgument, "Radiance HDR file size is invalid")};
    }
    auto width = int {};
    auto height = int {};
    auto pixels = HdrPixelBuffer {stbi_loadf_from_memory(reinterpret_cast<const stbi_uc*>(bytes.data()),
                                                         static_cast<int>(bytes.size()),
                                                         &width,
                                                         &height,
                                                         nullptr,
                                                         static_cast<int>(hdrPixelComponents)),
                                  stbi_image_free};
    if (!pixels)
    {
        const auto* reason = stbi_failure_reason();
        return std::unexpected {makeError(ErrorCode::InvalidArgument,
                                          std::string {"Could not decode Radiance HDR image: "} +
                                              (reason == nullptr ? "unknown decoder error" : reason))};
    }
    return DecodedHdrPixels {.width = width, .height = height, .pixels = std::move(pixels)};
}

auto hasValidHdrRadiance(std::span<const float> channels) -> bool
{
    return std::ranges::all_of(channels, [](float value) {
        return std::isfinite(value) && value >= 0.0F;
    });
}
}

auto readImageBytes(const AssetIo& filesystem, const char* path) -> Result<std::vector<std::byte>>
{
    const auto resolved = filesystem.resolve(path);
    if (!resolved)
    {
        return std::unexpected {resolved.error()};
    }
    auto error = std::error_code {};
    if (!std::filesystem::is_regular_file(*resolved, error))
    {
        return std::unexpected {makeError(ErrorCode::InvalidArgument, "Image file size is invalid")};
    }
    auto file = std::ifstream {*resolved, std::ios::binary};
    if (!file)
    {
        return std::unexpected {makeError(ErrorCode::BackendFailure, "Could not open image")};
    }
    return readEncodedImage(file);
}

auto decodeImage(std::span<const std::byte> bytes) -> Result<DecodedImage>
{
    if (bytes.empty() || bytes.size() > static_cast<std::size_t>(std::numeric_limits<int>::max()))
    {
        return std::unexpected {makeError(ErrorCode::InvalidArgument, "Encoded texture image size is invalid")};
    }
    auto width = int {};
    auto height = int {};
    auto pixels = std::unique_ptr<stbi_uc, decltype(&stbi_image_free)> {
        stbi_load_from_memory(reinterpret_cast<const stbi_uc*>(bytes.data()),
                              static_cast<int>(bytes.size()),
                              &width,
                              &height,
                              nullptr,
                              STBI_rgb_alpha),
        stbi_image_free};
    if (!pixels)
    {
        return std::unexpected {makeError(ErrorCode::InvalidArgument,
                                          std::string {"Could not decode texture image: "} + stbi_failure_reason())};
    }
    const auto byteCount = imageBytes(static_cast<std::uint32_t>(width), static_cast<std::uint32_t>(height));
    if (!byteCount)
    {
        return std::unexpected {byteCount.error()};
    }
    auto image = DecodedImage {.width = static_cast<std::uint32_t>(width),
                               .height = static_cast<std::uint32_t>(height),
                               .rgba = std::vector<std::byte>(*byteCount)};
    std::memcpy(image.rgba.data(), pixels.get(), *byteCount);
    return image;
}

auto decodeHdrImage(std::span<const std::byte> bytes) -> Result<DecodedHdrImage>
{
    auto decoded = decodeHdrPixels(bytes);
    if (!decoded)
    {
        return std::unexpected {std::move(decoded.error())};
    }
    const auto channelCount = hdrChannelCount(decoded->width, decoded->height);
    if (!channelCount)
    {
        return std::unexpected {channelCount.error()};
    }
    const auto channels = std::span {decoded->pixels.get(), *channelCount};
    if (!hasValidHdrRadiance(channels))
    {
        return std::unexpected {makeError(ErrorCode::InvalidArgument, "Radiance HDR contains invalid radiance")};
    }
    return DecodedHdrImage {.width = static_cast<std::uint32_t>(decoded->width),
                            .height = static_cast<std::uint32_t>(decoded->height),
                            .rgb = std::vector<float>(channels.begin(), channels.end())};
}

auto decodeEmbeddedImage(const aiTexture& texture) -> Result<DecodedImage>
{
    if (texture.mHeight != 0)
    {
        return fromUncompressed(texture);
    }
    const auto bytes = std::span {reinterpret_cast<const std::byte*>(texture.pcData), texture.mWidth};
    return decodeImage(bytes);
}
}
