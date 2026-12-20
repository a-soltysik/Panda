#pragma once

#include <assimp/scene.h>

#include <filesystem>
#include <optional>
#include <panda/Engine.hpp>
#include <panda/Error.hpp>
#include <panda/geometry/Geometry.hpp>
#include <panda/import/Import.hpp>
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
    panda::geometry::Geometry geometry;
};

struct CpuTexture
{
    std::string selector;
    std::string sourceIdentity;
    panda::resources::PixelFormat format {panda::resources::PixelFormat::Undefined};
    panda::resources::TextureMipPolicy mipPolicy {panda::resources::TextureMipPolicy::SingleLevel};
    panda::resources::TextureSamplerDesc sampler;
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

[[nodiscard]] auto convertGeometry(const aiMesh& mesh) -> panda::geometry::Geometry;
[[nodiscard]] auto uploadModelMesh(const Engine& engine,
                                   const panda::geometry::Geometry& geometry,
                                   ::panda::detail::SceneAssetOrigin origin) -> Result<panda::resources::Mesh>;
[[nodiscard]] auto convertMaterial(const aiScene& scene, const AssetIo& filesystem, unsigned int index, CpuAsset& asset)
    -> CpuMaterial;
[[nodiscard]] auto uploadModelTexture(const Engine& engine,
                                      const CpuTexture& texture,
                                      ::panda::detail::SceneAssetOrigin origin) -> Result<panda::resources::Texture>;
}
