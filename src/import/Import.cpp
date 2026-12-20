#include <assimp/matrix4x4.h>
#include <assimp/mesh.h>
#include <assimp/postprocess.h>
#include <assimp/quaternion.h>
#include <assimp/scene.h>
#include <assimp/vector3.h>

#include <algorithm>
#include <assimp/Importer.hpp>
#include <exception>
#include <expected>
#include <filesystem>
#include <memory>
#include <new>
#include <optional>
#include <panda/Engine.hpp>
#include <panda/Error.hpp>
#include <panda/import/Import.hpp>
#include <panda/math/Transform.hpp>
#include <panda/resources/Texture.hpp>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "AssetIo.hpp"
#include "AssimpScene.hpp"

namespace panda::import
{
namespace detail
{
struct ImportedAssetData
{
    std::filesystem::path sourceFile;
    ImportedNode root;
    std::vector<ImportedMesh> meshes;
    std::vector<ImportedTexture> textures;
    std::vector<ImportedMaterial> materials;
    std::vector<ImportWarning> warnings;
};

struct ImportedAssetFactory
{
    [[nodiscard]] static auto create(ImportedAssetData asset) -> ImportedAsset
    {
        return ImportedAsset {std::move(asset)};
    }
};
}

namespace
{
using detail::CpuAsset;
using detail::ImportedAssetData;
using detail::ResolvedAssetPaths;

auto nodeTransform(const aiMatrix4x4& matrix) -> math::Transform
{
    auto scale = aiVector3D {};
    auto rotation = aiQuaternion {};
    auto position = aiVector3D {};
    matrix.Decompose(scale, rotation, position);
    return {
        .position = {position.x, position.y, position.z},
        .rotation = {rotation.w, rotation.x, rotation.y, rotation.z},
        .scale = {scale.x, scale.y, scale.z}
    };
}

// NOLINTNEXTLINE(misc-no-recursion) Imported node depth is checked before descending.
auto convertNode(const aiNode& source, unsigned int depth = 0) -> ImportedNode
{
    if (depth == 128)
    {
        throw std::invalid_argument {"Model node hierarchy exceeds supported depth"};
    }
    auto node = ImportedNode {.name = source.mName.C_Str(),
                              .localTransform = nodeTransform(source.mTransformation),
                              .meshSelectors = {},
                              .children = {}};
    for (const auto index : std::span {source.mMeshes, source.mNumMeshes})
    {
        node.meshSelectors.push_back("mesh/" + std::to_string(index));
    }
    for (const auto* child : std::span {source.mChildren, source.mNumChildren})
    {
        node.children.push_back(convertNode(*child, depth + 1));
    }
    return node;
}

void warn(CpuAsset& asset, ImportWarningCode code, std::string message, std::string selector = {})
{
    asset.warnings.push_back({.code = code, .message = std::move(message), .selector = std::move(selector)});
}

void warnSceneFeatures(CpuAsset& asset, const aiScene& scene)
{
    if (scene.HasAnimations())
    {
        warn(asset, ImportWarningCode::UnsupportedAnimation, "Animations were omitted");
    }
    if (scene.HasCameras())
    {
        warn(asset, ImportWarningCode::UnsupportedCamera, "Cameras were omitted");
    }
    if (scene.HasLights())
    {
        warn(asset, ImportWarningCode::UnsupportedLight, "Lights were omitted");
    }
}

void readMesh(CpuAsset& asset, const aiMesh& mesh, unsigned int index)
{
    const auto selector = "mesh/" + std::to_string(index);
    if (mesh.HasBones())
    {
        warn(asset, ImportWarningCode::UnsupportedSkinning, "Skinning was omitted", selector);
    }
    if (mesh.mNumAnimMeshes != 0)
    {
        warn(asset, ImportWarningCode::UnsupportedMorphTargets, "Morph targets were omitted", selector);
    }
    if (mesh.HasTextureCoords(1) || mesh.HasVertexColors(1))
    {
        warn(asset, ImportWarningCode::UnsupportedVertexData, "Extra vertex data was omitted", selector);
    }
    auto& material = asset.materials.at(mesh.mMaterialIndex);
    if (material.textures.normal && !mesh.HasTangentsAndBitangents())
    {
        material.textures.normal.reset();
        warn(asset, ImportWarningCode::NormalMapDisabled, "Normal map requires UV0 and tangents", selector);
    }
    asset.meshes.push_back({.selector = selector,
                            .materialSelector = material.imported.selector,
                            .geometry = detail::convertGeometry(mesh)});
}

auto convertModel(const aiScene& source, const detail::AssetIo& filesystem, const std::filesystem::path& file)
    -> CpuAsset
{
    auto asset = CpuAsset {};
    asset.sourceFile = file;
    asset.root = convertNode(*source.mRootNode);
    warnSceneFeatures(asset, source);
    for (auto index = 0U; index < source.mNumMaterials; ++index)
    {
        asset.materials.push_back(detail::convertMaterial(source, filesystem, index, asset));
    }
    const auto meshes = std::span {source.mMeshes, source.mNumMeshes};
    for (auto index = 0U; index < source.mNumMeshes; ++index)
    {
        readMesh(asset, *meshes[index], index);
    }
    return asset;
}

auto parseModel(const ResolvedAssetPaths& paths, const ImportOptions& options) -> Result<CpuAsset>
{
    auto importer = Assimp::Importer {};
    auto handler = std::make_unique<detail::AssetIo>(paths.root, paths.source);
    auto& filesystem = *handler;
    importer.SetIOHandler(handler.release());
    static constexpr auto flags =
        static_cast<unsigned int>(aiProcess_Triangulate) | static_cast<unsigned int>(aiProcess_GenSmoothNormals) |
        static_cast<unsigned int>(aiProcess_CalcTangentSpace) |
        static_cast<unsigned int>(aiProcess_ValidateDataStructure) | static_cast<unsigned int>(aiProcess_FlipUVs);
    const auto* source = importer.ReadFile(detail::toUtf8(paths.source), flags);
    if (source == nullptr || source->mRootNode == nullptr || !source->HasMeshes())
    {
        if (filesystem.getLastError())
        {
            return std::unexpected {*filesystem.getLastError()};
        }
        return std::unexpected {makeError(ErrorCode::InvalidArgument, importer.GetErrorString())};
    }
    auto asset = convertModel(*source, filesystem, paths.relativeSource);
    if (options.strict && !asset.warnings.empty())
    {
        return std::unexpected {makeError(ErrorCode::Unsupported, asset.warnings.front().message)};
    }
    return asset;
}

auto bindTextures(const ImportedAssetData& asset, detail::CpuMaterial& material) -> ImportedMaterial
{
    const auto get = [&asset](const std::optional<std::string>& selector) {
        const auto texture =
            selector ? std::ranges::find(asset.textures, *selector, &ImportedTexture::selector) : asset.textures.end();
        return texture != asset.textures.end() ? texture->texture : panda::resources::Texture {};
    };
    auto& values = material.imported.material;
    values.baseColorTexture = get(material.textures.baseColor);
    values.metallicRoughnessTexture = get(material.textures.metallicRoughness);
    values.emissiveTexture = get(material.textures.emissive);
    values.normalTexture = get(material.textures.normal);
    values.occlusionTexture = get(material.textures.occlusion);
    return std::move(material.imported);
}

auto uploadMeshes(const Engine& engine,
                  const std::filesystem::path& file,
                  CpuAsset& source,
                  const ImportOptions& options) -> Result<std::vector<ImportedMesh>>
{
    auto meshes = std::vector<ImportedMesh> {};
    for (auto& item : source.meshes)
    {
        auto mesh = detail::uploadModelMesh(engine, item.geometry, {.file = file, .selector = item.selector});
        if (!mesh)
        {
            return std::unexpected {mesh.error()};
        }
        meshes.push_back(
            {.selector = std::move(item.selector),
             .mesh = std::move(*mesh),
             .materialSelector = std::move(item.materialSelector),
             .cpuGeometry = options.retainCpuMesh ? std::optional {std::move(item.geometry)} : std::nullopt});
    }
    return meshes;
}

auto uploadModel(const Engine& engine, const std::filesystem::path& file, CpuAsset source, const ImportOptions& options)
    -> Result<ImportedAssetData>
{
    auto asset = ImportedAssetData {};
    asset.sourceFile = std::move(source.sourceFile);
    asset.root = std::move(source.root);
    asset.warnings = std::move(source.warnings);
    for (const auto& item : source.textures)
    {
        auto texture = detail::uploadModelTexture(engine, item, {.file = file, .selector = item.selector});
        if (!texture)
        {
            return std::unexpected {texture.error()};
        }
        asset.textures.push_back({.selector = item.selector, .texture = std::move(*texture)});
    }
    for (auto& material : source.materials)
    {
        asset.materials.push_back(bindTextures(asset, material));
    }
    return uploadMeshes(engine, file, source, options).transform([&](std::vector<ImportedMesh>&& meshes) {
        asset.meshes = std::move(meshes);
        return std::move(asset);
    });
}

auto loadAsset(const Engine& engine, const ResolvedAssetPaths& paths, const ImportOptions& options)
    -> Result<ImportedAssetData>
{
    return parseModel(paths, options).and_then([&](CpuAsset&& source) {
        return uploadModel(engine, paths.source, std::move(source), options);
    });
}

auto loadAssetWithErrorTranslation(const Engine& engine,
                                   const std::filesystem::path& assetRoot,
                                   const std::filesystem::path& sourceFile,
                                   const ImportOptions& options) -> Result<ImportedAssetData>
{
    try
    {
        return detail::resolveAssetPaths(assetRoot, sourceFile).and_then([&](const ResolvedAssetPaths& paths) {
            return loadAsset(engine, paths, options);
        });
    }
    catch (const std::invalid_argument& error)
    {
        return std::unexpected {makeError(ErrorCode::InvalidArgument, error.what())};
    }
    catch (const std::bad_alloc& error)
    {
        return std::unexpected {makeError(ErrorCode::ResourceExhausted, error.what())};
    }
    catch (const std::length_error& error)
    {
        return std::unexpected {makeError(ErrorCode::ResourceExhausted, error.what())};
    }
    catch (const std::exception& error)
    {
        return std::unexpected {makeError(ErrorCode::BackendFailure, error.what())};
    }
}

template <typename Resource>
auto findResource(const std::vector<Resource>& resources, std::string_view selector) noexcept -> const Resource*
{
    const auto found = std::ranges::find(resources, selector, &Resource::selector);
    return found == resources.end() ? nullptr : &*found;
}
}

ImportedAsset::ImportedAsset(detail::ImportedAssetData asset)
    : sourceFile {std::move(asset.sourceFile)},
      root {std::move(asset.root)},
      _meshes {std::move(asset.meshes)},
      _textures {std::move(asset.textures)},
      _materials {std::move(asset.materials)},
      _warnings {std::move(asset.warnings)}
{
}

auto ImportedAsset::getMeshes() const noexcept -> std::span<const ImportedMesh>
{
    return _meshes;
}

auto ImportedAsset::getTextures() const noexcept -> std::span<const ImportedTexture>
{
    return _textures;
}

auto ImportedAsset::getMaterials() const noexcept -> std::span<const ImportedMaterial>
{
    return _materials;
}

auto ImportedAsset::getWarnings() const noexcept -> std::span<const ImportWarning>
{
    return _warnings;
}

auto loadModel(const Engine& engine,
               const std::filesystem::path& assetRoot,
               const std::filesystem::path& sourceFile,
               const ImportOptions& options) -> Result<ImportedAsset>
{
    if (!engine.isValid())
    {
        return std::unexpected {makeError(ErrorCode::InvalidArgument, "Model import requires a live Engine")};
    }
    return loadAssetWithErrorTranslation(engine, assetRoot, sourceFile, options)
        .transform([](detail::ImportedAssetData&& asset) {
            return detail::ImportedAssetFactory::create(std::move(asset));
        });
}

auto ImportedAsset::findMesh(std::string_view selector) const noexcept -> const ImportedMesh*
{
    return findResource(_meshes, selector);
}

auto ImportedAsset::findTexture(std::string_view selector) const noexcept -> const ImportedTexture*
{
    return findResource(_textures, selector);
}

auto ImportedAsset::findMaterial(std::string_view selector) const noexcept -> const ImportedMaterial*
{
    return findResource(_materials, selector);
}
}
