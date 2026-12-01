#pragma once

#include <assimp/scene.h>

#include <filesystem>
#include <optional>
#include <panda/base/Error.hpp>
#include <panda/geometry/Geometry.hpp>
#include <panda/import/Importer.hpp>
#include <panda/resources/PixelFormat.hpp>
#include <panda/resources/Texture.hpp>
#include <string>
#include <vector>

#include "AssetIo.hpp"
#include "TextureDecoder.hpp"
#include "vulkan/resources/SceneAssetOrigin.hpp"

namespace panda::import::detail
{
struct MaterialTextureSelectors
{
    std::optional<std::string> baseColor;
    std::optional<std::string> metallicRoughness;
    std::optional<std::string> emissive;
    std::optional<std::string> normal;
    std::optional<std::string> occlusion;
};

struct CpuMaterial
{
    ImportedMaterial imported;
    MaterialTextureSelectors textures;
};

struct CpuMesh
{
    std::string selector;
    std::string materialSelector;
    Geometry geometry;
};

struct CpuTexture
{
    std::string selector;
    std::string sourceIdentity;
    PixelFormat format {PixelFormat::Undefined};
    TextureMipPolicy mipPolicy {TextureMipPolicy::SingleLevel};
    TextureSamplerDesc sampler;
    DecodedImage image;
};

struct CpuAsset
{
    std::filesystem::path sourceFile;
    ImportedNode root;
    std::vector<CpuMesh> meshes;
    std::vector<CpuTexture> textures;
    std::vector<CpuMaterial> materials;
    std::vector<ImportWarning> warnings;
};

[[nodiscard]] auto convertGeometry(const aiMesh& mesh) -> Geometry;
[[nodiscard]] auto uploadModelMesh(const Engine& engine,
                                   const Geometry& geometry,
                                   ::panda::detail::SceneAssetOrigin origin) -> Result<Mesh>;
[[nodiscard]] auto convertMaterial(const aiScene& scene, const AssetIo& filesystem, unsigned int index, CpuAsset& asset)
    -> CpuMaterial;
[[nodiscard]] auto uploadModelTexture(const Engine& engine,
                                      const CpuTexture& texture,
                                      ::panda::detail::SceneAssetOrigin origin) -> Result<Texture>;
}
