#pragma once

/// @file
/// Blocking import of bounded static model assets.

#include <cstdint>
#include <filesystem>
#include <optional>
#include <panda/base/Error.hpp>
#include <panda/geometry/Geometry.hpp>
#include <panda/math/Transform.hpp>
#include <panda/rendering/RenderView.hpp>
#include <panda/resources/Mesh.hpp>
#include <panda/resources/Texture.hpp>
#include <panda/scene/Scene.hpp>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace panda
{
class Engine;
}

namespace panda::import
{
class Importer;

namespace detail
{
struct ImportedAssetData;
}

/// @brief Warning raised when imported content cannot be represented without loss.
enum class ImportWarningCode : std::uint8_t
{
    UnsupportedAnimation,
    UnsupportedSkinning,
    UnsupportedMorphTargets,
    UnsupportedCamera,
    UnsupportedLight,
    UnsupportedVertexData,
    UnsupportedMaterialFeature,
    TextureUnavailable,
    NormalMapDisabled,
    TransformNotRepresentable,
};

/// @brief One structured loss or unsupported-feature report.
struct ImportWarning
{
    ImportWarningCode code {ImportWarningCode::UnsupportedMaterialFeature};
    std::string message;
    std::string selector;
};

/// @brief Import behavior that affects retained host data and warning handling.
struct ImportOptions
{
    /// Reject any import that would produce one or more warnings.
    bool strict {false};
    /// Keep an additional CPU copy of every imported mesh geometry; off by default.
    bool retainCpuMesh {false};
};

/// @brief A node in the source model hierarchy, with selectors for attached meshes.
struct ImportedNode
{
    std::string name;
    Transform localTransform {};
    std::vector<std::string> meshSelectors;
    std::vector<ImportedNode> children;
};

/// @brief One uploaded mesh and its source material selector.
struct ImportedMesh
{
    std::string selector;
    Mesh mesh;
    std::string materialSelector;
    std::optional<Geometry> cpuGeometry;
};

/// @brief One imported and uploaded texture with a stable source selector.
struct ImportedTexture
{
    std::string selector;
    Texture texture;
};

/// @brief One material converted to Panda's built-in material model.
struct ImportedMaterial
{
    std::string selector;
    Material material;
};

/// @brief Scene entities and material IDs created by one successful instantiation.
struct ImportedInstance
{
    scene::Entity root;
    /// One source mesh selector to its entities, ordered by selector.
    std::vector<std::pair<std::string, std::vector<scene::Entity>>> objects;
    /// One source material selector to its registered ID, ordered by selector.
    std::vector<std::pair<std::string, scene::MaterialId>> materials;
};

/// @brief Owned GPU resources, source hierarchy and warnings for one imported file.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes) Source metadata stays public; resource collections are borrowed through const spans.
struct ImportedAsset
{
public:
    ImportedAsset() = default;

    /// Normalized path relative to the asset root; safe to persist in an application document.
    // NOLINTBEGIN(cppcoreguidelines-non-private-member-variables-in-classes) Preserve public source metadata access.
    std::filesystem::path sourceFile;
    ImportedNode root;
    // NOLINTEND(cppcoreguidelines-non-private-member-variables-in-classes)

    /// @brief Borrows the imported meshes.
    /// @return A read-only view valid while this asset remains alive and is not replaced.
    [[nodiscard]] auto getMeshes() const noexcept -> std::span<const ImportedMesh>;
    /// @brief Borrows the imported textures.
    /// @return A read-only view valid while this asset remains alive and is not replaced.
    [[nodiscard]] auto getTextures() const noexcept -> std::span<const ImportedTexture>;
    /// @brief Borrows the imported materials.
    /// @return A read-only view valid while this asset remains alive and is not replaced.
    [[nodiscard]] auto getMaterials() const noexcept -> std::span<const ImportedMaterial>;
    /// @brief Borrows the import warnings.
    /// @return A read-only view valid while this asset remains alive and is not replaced.
    [[nodiscard]] auto getWarnings() const noexcept -> std::span<const ImportWarning>;

    /// @brief Finds an imported resource by its source selector.
    /// @return A borrowed entry valid while this asset remains alive and is not replaced, or null if absent.
    [[nodiscard]] auto findMesh(std::string_view selector) const noexcept -> const ImportedMesh*;
    /// @brief Finds an imported resource by its source selector.
    /// @return A borrowed entry valid while this asset remains alive and is not replaced, or null if absent.
    [[nodiscard]] auto findTexture(std::string_view selector) const noexcept -> const ImportedTexture*;
    /// @brief Finds an imported source material by its selector.
    /// @return A borrowed entry valid while this asset remains alive and is not replaced, or null if absent.
    [[nodiscard]] auto findMaterial(std::string_view selector) const noexcept -> const ImportedMaterial*;
    /// @brief Adds the hierarchy and its materials to a scene as one recoverable operation.
    /// @param target Scene that will own the new objects and registered materials.
    /// @param parent Optional existing parent in target; foreign or stale handles are rejected.
    /// @return Entity and selector mappings, or an error with target left unchanged.
    [[nodiscard]] auto instantiate(scene::Scene& target, std::optional<scene::Entity> parent = std::nullopt) const
        -> Result<ImportedInstance>;

private:
    friend class Importer;

    explicit ImportedAsset(detail::ImportedAssetData asset);

    std::vector<ImportedMesh> _meshes;
    std::vector<ImportedTexture> _textures;
    std::vector<ImportedMaterial> _materials;
    std::vector<ImportWarning> _warnings;
};

// NOLINTEND(misc-non-private-member-variables-in-classes)

/// @brief Imports supported model formats and HDR environments from one bounded asset root.
class Importer final
{
public:
    /// @brief Imports one model and synchronously uploads all generated resources.
    /// @param engine Engine that owns the returned mesh and texture handles.
    /// @param assetRoot Explicit root for the model and all external references.
    /// @param sourceFile Relative model path beneath assetRoot; absolute paths are rejected.
    /// @param options Controls strict warnings and CPU mesh retention.
    /// @return The complete imported asset, or an error. No partial asset is returned.
    /// Blocks on the calling thread until its mesh and texture uploads are complete.
    [[nodiscard]] static auto loadModel(const Engine& engine,
                                        const std::filesystem::path& assetRoot,
                                        const std::filesystem::path& sourceFile,
                                        const ImportOptions& options = {}) -> Result<ImportedAsset>;

    /// @brief Loads a Radiance HDR panorama as engine-owned skybox and lighting maps.
    /// @param engine Engine that owns the returned texture handles.
    /// @param assetRoot Root directory for the image; all source paths must remain beneath it.
    /// @param sourceFile Relative equirectangular .hdr image path beneath assetRoot.
    /// @return Uploaded environment maps, or a path, decode, allocation or upload error.
    /// Reads and preprocesses on the calling thread, then waits for uploads to complete.
    [[nodiscard]] static auto loadEnvironment(const Engine& engine,
                                              const std::filesystem::path& assetRoot,
                                              const std::filesystem::path& sourceFile) -> Result<Environment>;
};
}
