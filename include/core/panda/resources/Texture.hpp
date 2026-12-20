#pragma once

/// @file
/// Shared ownership of fixed-size 2D images and cubemaps.

#include <bit>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <glm/vec2.hpp>
#include <memory>
#include <optional>
#include <panda/resources/PixelFormat.hpp>

namespace panda::resources
{
class Texture;
}

namespace std
{
template <>
struct hash<panda::resources::Texture>;
}

namespace panda::detail
{
class TextureResource;
}

namespace panda::resources
{
class ResourceManager;

/// @brief Supported operations for a public texture.
enum class TextureUsage : std::uint8_t
{
    /// No operation; texture creation rejects this value.
    None = 0,
    /// Texture may receive data through UploadBatch.
    TransferDestination = 1U << 0U,
    /// Texture may be sampled by a shader.
    Sampled = 1U << 1U,
};

/// @brief How a texture's mip chain is supplied during upload.
enum class TextureMipPolicy : std::uint8_t
{
    /// Allocate only the base level.
    SingleLevel,
    /// Allocate a full mip chain and upload every level of every image layer.
    Supplied,
    /// Generate a full 2D mip chain from its base image by downsampling
    /// RGBA8/BGRA8 UNORM or sRGB formats.
    Generate,
    /// Generate cubemap roughness mips from six full base-level faces using GGX filtering.
    /// Requires a square Rgba16Float CubeMap and nonzero specularEnvironmentSamplesPerTexel.
    GenerateSpecularEnvironment,
};

/// @brief Image view type created for a public texture.
enum class TextureType : std::uint8_t
{
    /// A two-dimensional image with one array layer.
    Texture2D,
    /// A square, six-face linear Rgba16Float image; uploads use Vulkan cube-face
    /// layer order.
    CubeMap,
};

/// @brief Addressing at one edge of a sampled 2D texture.
enum class TextureAddressMode : std::uint8_t
{
    Repeat,
    MirroredRepeat,
    ClampToEdge,
};

/// @brief Texel filter used for texture magnification or minification.
enum class TextureFilterMode : std::uint8_t
{
    /// Select the closest texel.
    Nearest,
    /// Interpolate neighboring texels.
    Linear,
};

/// @brief Filter used between mip levels during minification.
enum class TextureMipmapFilterMode : std::uint8_t
{
    /// Select the closest mip level.
    Nearest,
    /// Interpolate between neighboring mip levels.
    Linear,
};

/// @brief Optional per-texture sampling override.
/// Explicit fields override their matching filter or address setting. Missing filter fields follow
/// the Engine preset, and missing address fields follow TextureDesc::addressMode.
struct TextureSamplerDesc
{
    /// Optional filter used when shrinking the image; absence follows the Engine preset.
    std::optional<TextureFilterMode> minFilter {};
    /// Optional filter used when enlarging the image; absence follows the Engine preset.
    std::optional<TextureFilterMode> magFilter {};
    /// Optional filter between mip levels; absence follows the Engine preset.
    std::optional<TextureMipmapFilterMode> mipmapFilter {};
    /// Optional horizontal addressing; absence follows TextureDesc::addressMode.
    std::optional<TextureAddressMode> addressModeU {};
    /// Optional vertical addressing; absence follows TextureDesc::addressMode.
    std::optional<TextureAddressMode> addressModeV {};
};
}

namespace panda::detail
{
inline constexpr auto defaultSpecularEnvironmentSamplesPerTexel = std::uint32_t {128};
class TextureResource;
}

namespace panda::resources
{
/// @brief Creation parameters for one fixed-size, optimal-tiled 2D image or cubemap.
struct TextureDesc
{
    /// Nonzero extent in texels; x is width and y is height.
    glm::uvec2 extent;
    /// Concrete format from Panda's supported catalog.
    PixelFormat format;
    /// Combination of supported texture operations; must include Sampled for its default view.
    TextureUsage usage;
    /// Single level by default; supplied and generated policies allocate the full mip chain.
    TextureMipPolicy mipPolicy {TextureMipPolicy::SingleLevel};
    /// Nonzero GGX importance samples per output texel for GenerateSpecularEnvironment;
    /// defaults to 128.
    std::uint32_t specularEnvironmentSamplesPerTexel {detail::defaultSpecularEnvironmentSamplesPerTexel};
    /// How UV coordinates outside [0,1] are handled on both axes.
    TextureAddressMode addressMode {TextureAddressMode::Repeat};
    /// Image view type; CubeMap requires square Rgba16Float data.
    TextureType type {TextureType::Texture2D};
    /// Optional per-texture sampler overrides. Unspecified filter fields use the Engine preset;
    /// unspecified address axes use addressMode.
    std::optional<TextureSamplerDesc> sampler {};
};

/// @brief Copyable resource owner. Engine outlives every copy.
/// Creation and final release are serialized with Engine operations. Copies retain
/// the same image and do not synchronize GPU use; no GPU work is submitted here.
class Texture final
{
public:
    /// @brief Creates an empty handle.
    Texture();
    /// @brief Retains the same image without copying its contents.
    Texture(const Texture& other);
    /// @brief Releases the previous image and retains other's image.
    auto operator=(const Texture& other) -> Texture&;
    /// @brief Transfers ownership and leaves other empty.
    Texture(Texture&& other) noexcept;
    /// @brief Releases the previous image and transfers ownership.
    auto operator=(Texture&& other) noexcept -> Texture&;
    /// @brief Releases one owner; the last owner destroys the image before its allocation.
    ~Texture();
    /// @brief Reports whether this handle retains an image.
    [[nodiscard]] auto isValid() const noexcept -> bool;

    /// @brief Process-local resource ID shared by copies of this handle. Empty handles return zero.
    [[nodiscard]] auto getId() const noexcept -> std::uint64_t;
    /// @brief Compares whether two handles retain the same image resource.
    [[nodiscard]] auto operator==(const Texture& other) const noexcept -> bool;
    /// @brief Returns the image extent in texels (x is width, y is height), or zero for an empty handle.
    [[nodiscard]] auto getExtent() const noexcept -> glm::uvec2;
    /// @brief Returns the selected format, or Undefined for an empty handle.
    [[nodiscard]] auto getFormat() const noexcept -> PixelFormat;
    /// @brief Returns the view type, or Texture2D for an empty handle.
    [[nodiscard]] auto getType() const noexcept -> TextureType;
    /// @brief Returns the creation usage, or None for an empty handle.
    [[nodiscard]] auto getUsage() const noexcept -> TextureUsage;
    /// @brief Returns the allocated mip-level count, or zero for an empty handle.
    [[nodiscard]] auto getMipLevels() const noexcept -> std::uint32_t;

private:
    friend class ResourceManager;
    friend class panda::detail::TextureResource;
    friend struct std::hash<panda::resources::Texture>;
    explicit Texture(std::shared_ptr<panda::detail::TextureResource> resource);
    std::shared_ptr<panda::detail::TextureResource> _resource;
    std::uint64_t _id {0};
};

/// @brief Combines two texture operation flags.
[[nodiscard]] constexpr auto operator|(TextureUsage left, TextureUsage right) noexcept -> TextureUsage
{
    return std::bit_cast<TextureUsage>(
        static_cast<std::uint8_t>(static_cast<std::uint32_t>(left) | static_cast<std::uint32_t>(right)));
}

/// @brief Returns the texture operation flags present in both values.
[[nodiscard]] constexpr auto operator&(TextureUsage left, TextureUsage right) noexcept -> TextureUsage
{
    return std::bit_cast<TextureUsage>(
        static_cast<std::uint8_t>(static_cast<std::uint32_t>(left) & static_cast<std::uint32_t>(right)));
}

/// @brief Adds texture operation flags to the left-hand value.
constexpr auto operator|=(TextureUsage& left, TextureUsage right) noexcept -> TextureUsage&
{
    left = left | right;
    return left;
}
}

namespace std
{
template <>
/// @brief Hashes Texture handles for unordered containers.
struct hash<panda::resources::Texture>
{
    /// @brief Computes a hash consistent with Texture equality.
    /// @param texture Texture handle to hash.
    /// @return Hash value for the handle's resource identity.
    [[nodiscard]] auto operator()(const panda::resources::Texture& texture) const noexcept -> std::size_t;
};
}
