#include <AssetLib/glTF2/glTF2Asset.h>
#include <assimp/GltfMaterial.h>
#include <assimp/material.h>
#include <assimp/scene.h>
#include <assimp/types.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
#include <expected>
#include <optional>
#include <panda/Engine.hpp>
#include <panda/Error.hpp>
#include <panda/import/Import.hpp>
#include <panda/rendering/RenderView.hpp>
#include <panda/resources/PixelFormat.hpp>
#include <panda/resources/Texture.hpp>
#include <panda/submission/CompletionPoint.hpp>
#include <panda/submission/SubmissionManager.hpp>
#include <panda/submission/UploadBatch.hpp>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>

#include "AssetIo.hpp"
#include "AssimpScene.hpp"
#include "SceneAssetAccess.hpp"
#include "TextureDecoder.hpp"
#include "vulkan/resources/SceneAssetOrigin.hpp"

namespace panda::import::detail
{
namespace
{

struct TextureSlot
{
    std::string_view name;
    aiTextureType type;
    panda::resources::PixelFormat format;
    std::optional<std::string> MaterialTextureSelectors::* member;
};

constexpr auto slots = std::array {
    TextureSlot {.name = "color",
                 .type = aiTextureType_BASE_COLOR,
                 .format = panda::resources::PixelFormat::Rgba8Srgb,
                 .member = &MaterialTextureSelectors::baseColor        },
    TextureSlot {.name = "emissive",
                 .type = aiTextureType_EMISSIVE,
                 .format = panda::resources::PixelFormat::Rgba8Srgb,
                 .member = &MaterialTextureSelectors::emissive         },
    TextureSlot {.name = "normal",
                 .type = aiTextureType_NORMALS,
                 .format = panda::resources::PixelFormat::Rgba8Unorm,
                 .member = &MaterialTextureSelectors::normal           },
    TextureSlot {.name = "metallicRoughness",
                 .type = aiTextureType_GLTF_METALLIC_ROUGHNESS,
                 .format = panda::resources::PixelFormat::Rgba8Unorm,
                 .member = &MaterialTextureSelectors::metallicRoughness},
    TextureSlot {.name = "occlusion",
                 .type = aiTextureType_LIGHTMAP,
                 .format = panda::resources::PixelFormat::Rgba8Unorm,
                 .member = &MaterialTextureSelectors::occlusion        }
};

auto wrap(aiTextureMapMode mode) -> panda::resources::TextureAddressMode
{
    switch (mode)
    {
    case aiTextureMapMode_Wrap:
        return panda::resources::TextureAddressMode::Repeat;
    case aiTextureMapMode_Clamp:
        return panda::resources::TextureAddressMode::ClampToEdge;
    case aiTextureMapMode_Mirror:
        return panda::resources::TextureAddressMode::MirroredRepeat;
    case aiTextureMapMode_Decal:
    case _aiTextureMapMode_Force32Bit:
    default:
        break;
    }
    throw std::invalid_argument {"Unsupported GLB sampler wrap mode"};
}

using MinFilter = glTF2::SamplerMinFilter;
using MagFilter = glTF2::SamplerMagFilter;

auto readMinFilter(const aiMaterial& material, aiTextureType slot) -> MinFilter
{
    auto minificationValue = static_cast<int>(MinFilter::SamplerMinFilter_Linear_Mipmap_Linear);
    std::ignore = material.Get(AI_MATKEY_GLTF_MAPPINGFILTER_MIN(slot, 0), minificationValue);
    return static_cast<MinFilter>(minificationValue);
}

auto readMagFilter(const aiMaterial& material, aiTextureType slot) -> MagFilter
{
    auto magnificationValue = static_cast<int>(MagFilter::SamplerMagFilter_Linear);
    std::ignore = material.Get(AI_MATKEY_GLTF_MAPPINGFILTER_MAG(slot, 0), magnificationValue);
    const auto filter = static_cast<MagFilter>(magnificationValue);
    if (filter != MagFilter::SamplerMagFilter_Nearest && filter != MagFilter::SamplerMagFilter_Linear)
    {
        throw std::invalid_argument {"Invalid GLB magnification filter"};
    }
    return filter;
}

auto sampler(const aiMaterial& material, aiTextureType slot, const std::array<aiTextureMapMode, 3>& modes)
    -> std::pair<panda::resources::TextureSamplerDesc, panda::resources::TextureMipPolicy>
{
    const auto minification = readMinFilter(material, slot);
    const auto magnification = readMagFilter(material, slot);
    const auto mipmapped = minification >= MinFilter::SamplerMinFilter_Nearest_Mipmap_Nearest &&
                           minification <= MinFilter::SamplerMinFilter_Linear_Mipmap_Linear;
    if ((!mipmapped && minification != MinFilter::SamplerMinFilter_Nearest &&
         minification != MinFilter::SamplerMinFilter_Linear))
    {
        throw std::invalid_argument {"Invalid GLB sampler filter"};
    }
    const auto nearestTexel = minification == MinFilter::SamplerMinFilter_Nearest ||
                              minification == MinFilter::SamplerMinFilter_Nearest_Mipmap_Nearest ||
                              minification == MinFilter::SamplerMinFilter_Nearest_Mipmap_Linear;
    const auto nearestMip = minification == MinFilter::SamplerMinFilter_Nearest_Mipmap_Nearest ||
                            minification == MinFilter::SamplerMinFilter_Linear_Mipmap_Nearest;
    return {
        panda::resources::TextureSamplerDesc {.minFilter = nearestTexel ? panda::resources::TextureFilterMode::Nearest
                                                                        : panda::resources::TextureFilterMode::Linear,
                                              .magFilter = magnification == MagFilter::SamplerMagFilter_Nearest
                                                               ? panda::resources::TextureFilterMode::Nearest
                                                               : panda::resources::TextureFilterMode::Linear,
                                              .mipmapFilter = nearestMip
                                                                  ? panda::resources::TextureMipmapFilterMode::Nearest
                                                                  : panda::resources::TextureMipmapFilterMode::Linear,
                                              .addressModeU = wrap(modes[0]),
                                              .addressModeV = wrap(modes[1])},
        mipmapped ? panda::resources::TextureMipPolicy::Generate : panda::resources::TextureMipPolicy::SingleLevel
    };
}

auto uploadPixels(const panda::submission::SubmissionManager& submissions,
                  const panda::resources::Texture& texture,
                  std::span<const std::byte> pixels) -> Result<void>
{
    auto batch = submissions.createUploadBatch();
    return batch.write(texture, pixels)
        .and_then([&] {
            return batch.submit();
        })
        .and_then([&](auto point) {
            return submissions.waitCompletion(point, std::chrono::seconds {10});
        })
        .and_then([](panda::submission::WaitStatus status) -> Result<void> {
            if (status != panda::submission::WaitStatus::Completed)
            {
                return std::unexpected {makeError(ErrorCode::Timeout, "GLB texture upload timed out")};
            }
            return {};
        });
}

auto uploadImage(const Engine& engine,
                 const panda::resources::TextureDesc& description,
                 std::span<const std::byte> pixels) -> Result<panda::resources::Texture>
{
    return engine.getResourceManager().createTexture(description).and_then([&](panda::resources::Texture&& texture) {
        return uploadPixels(engine.getSubmissionManager(), texture, pixels).transform([&] {
            return std::move(texture);
        });
    });
}

auto decodeReferencedImage(const aiScene& scene, const AssetIo& filesystem, const aiString& reference)
    -> Result<DecodedImage>
{
    if (const auto* embedded = scene.GetEmbeddedTexture(reference.C_Str()))
    {
        return decodeEmbeddedImage(*embedded);
    }
    return readImageBytes(filesystem, reference.C_Str()).and_then([](const auto& bytes) {
        return decodeImage(bytes);
    });
}

auto imageIdentity(const aiScene& scene, const AssetIo& filesystem, const aiString& path) -> Result<std::string>
{
    const auto [embedded, index] = scene.GetEmbeddedTextureAndIndex(path.C_Str());
    if (embedded != nullptr)
    {
        return "*" + std::to_string(index);
    }
    return filesystem.resolve(path.C_Str()).transform([](const auto& file) {
        return toUtf8(file);
    });
}

auto loadTextureImage(const aiScene& scene, const AssetIo& filesystem, const aiString& path, CpuTexture texture)
    -> Result<std::optional<CpuTexture>>
{
    auto identity = imageIdentity(scene, filesystem, path);
    if (!identity)
    {
        return std::unexpected {identity.error()};
    }
    return decodeReferencedImage(scene, filesystem, path).transform([&](DecodedImage&& image) {
        texture.sourceIdentity = std::move(*identity);
        texture.image = std::move(image);
        return std::optional {std::move(texture)};
    });
}

auto readTexture(const aiScene& scene, const AssetIo& filesystem, const aiMaterial& material, const TextureSlot& slot)
    -> Result<std::optional<CpuTexture>>
{
    auto type = slot.type;
    if (type == aiTextureType_BASE_COLOR && material.GetTextureCount(type) == 0)
    {
        type = aiTextureType_DIFFUSE;
    }
    if (material.GetTextureCount(type) == 0)
    {
        return std::optional<CpuTexture> {};
    }
    auto path = aiString {};
    auto mapping = aiTextureMapping_UV;
    auto uv = 0U;
    auto modes = std::array<aiTextureMapMode, 3> {};
    if (material.GetTexture(type, 0, &path, &mapping, &uv, nullptr, nullptr, modes.data()) != AI_SUCCESS ||
        mapping != aiTextureMapping_UV || uv != 0)
    {
        return std::unexpected {makeError(ErrorCode::Unsupported, "Expected a texture using UV0")};
    }
    const auto [filtering, mip] = sampler(material, type, modes);
    return loadTextureImage(scene,
                            filesystem,
                            path,
                            {.selector = {},
                             .sourceIdentity = {},
                             .format = slot.format,
                             .mipPolicy = mip,
                             .sampler = filtering,
                             .image = {}});
}

auto samplerKey(const panda::resources::TextureSamplerDesc& sampler)
{
    return std::tie(sampler.minFilter,
                    sampler.magFilter,
                    sampler.mipmapFilter,
                    sampler.addressModeU,
                    sampler.addressModeV);
}

auto addTexture(CpuAsset& asset, CpuTexture texture, const std::string& selector) -> std::string
{
    // shortcut: equivalent slots decode twice, move this lookup before decoding if import time matters
    const auto cached = std::ranges::find_if(asset.textures, [&](const CpuTexture& other) {
        return other.sourceIdentity == texture.sourceIdentity && other.format == texture.format &&
               other.mipPolicy == texture.mipPolicy && samplerKey(other.sampler) == samplerKey(texture.sampler);
    });
    if (cached != asset.textures.end())
    {
        return cached->selector;
    }
    texture.selector = selector;
    asset.textures.push_back(std::move(texture));
    return selector;
}

void readMaterialAlpha(const aiMaterial& source, panda::rendering::Material& material)
{
    auto mode = aiString {};
    if (source.Get(AI_MATKEY_GLTF_ALPHAMODE, mode) == AI_SUCCESS)
    {
        const auto alpha = std::string_view {mode.C_Str()};
        if (alpha == "MASK")
        {
            material.alphaMode = panda::rendering::AlphaMode::Mask;
        }
        if (alpha == "BLEND")
        {
            material.alphaMode = panda::rendering::AlphaMode::Blend;
        }
        std::ignore = source.Get(AI_MATKEY_GLTF_ALPHACUTOFF, material.alphaCutoff);
        return;
    }
    if (source.Get(AI_MATKEY_OPACITY, material.baseColor.a) == AI_SUCCESS && material.baseColor.a < 1.0F)
    {
        material.alphaMode = panda::rendering::AlphaMode::Blend;
    }
}

auto readMaterialValues(const aiMaterial& source) -> panda::rendering::Material
{
    auto material = panda::rendering::Material {};
    auto color = aiColor4D {1.0F, 1.0F, 1.0F, 1.0F};
    if (source.Get(AI_MATKEY_BASE_COLOR, color) != AI_SUCCESS)
    {
        std::ignore = source.Get(AI_MATKEY_COLOR_DIFFUSE, color);
    }
    material.baseColor = {color.r, color.g, color.b, color.a};
    auto emissive = aiColor3D {};
    std::ignore = source.Get(AI_MATKEY_COLOR_EMISSIVE, emissive);
    material.emissive = {emissive.r, emissive.g, emissive.b};
    std::ignore = source.Get(AI_MATKEY_METALLIC_FACTOR, material.metallic);
    std::ignore = source.Get(AI_MATKEY_ROUGHNESS_FACTOR, material.roughness);
    auto doubleSided = 0;
    std::ignore = source.Get(AI_MATKEY_TWOSIDED, doubleSided);
    material.renderFace = doubleSided != 0 ? panda::rendering::RenderFace::Both : panda::rendering::RenderFace::Front;
    readMaterialAlpha(source, material);
    return material;
}
}

auto convertMaterial(const aiScene& scene, const AssetIo& filesystem, unsigned int index, CpuAsset& asset)
    -> CpuMaterial
{
    const auto materials = std::span {scene.mMaterials, scene.mNumMaterials};
    const auto& source = *materials[index];
    auto result = CpuMaterial {
        .imported = {.selector = "material/" + std::to_string(index), .material = readMaterialValues(source)},
        .textures = {}
    };
    for (const auto& slot : slots)
    {
        const auto selector = "texture/" + std::to_string(index) + "/" + std::string {slot.name};
        auto texture = readTexture(scene, filesystem, source, slot);
        if (!texture)
        {
            asset.warnings.push_back({.code = ImportWarningCode::TextureUnavailable,
                                      .message = texture.error().message,
                                      .selector = selector});
        }
        else if (*texture)
        {
            result.textures.*(slot.member) = addTexture(asset, std::move(**texture), selector);
        }
    }
    return result;
}

auto uploadModelTexture(const Engine& engine, const CpuTexture& texture, ::panda::detail::SceneAssetOrigin origin)
    -> Result<panda::resources::Texture>
{
    return uploadImage(engine,
                       {
                           .extent = {texture.image.width, texture.image.height},
                           .format = texture.format,
                           .usage = panda::resources::TextureUsage::TransferDestination |
                                    panda::resources::TextureUsage::Sampled,
                           .mipPolicy = texture.mipPolicy,
                           .sampler = texture.sampler
    },
                       texture.image.rgba)
        .transform([&](panda::resources::Texture&& handle) {
            ::panda::detail::SceneAssetAccess::setOrigin(handle, std::move(origin));
            return std::move(handle);
        });
}
}
