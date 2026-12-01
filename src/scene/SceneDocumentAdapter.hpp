#pragma once

#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <panda/base/Error.hpp>
#include <panda/scene/Scene.hpp>
#include <vector>

#include "SceneDocument.hpp"

namespace panda::scene::detail
{
class SceneState;
class AssetExport;
using AssetLookup = std::map<std::uint64_t, const SceneAsset*>;

class SceneAssetRegistry final
{
public:
    [[nodiscard]] auto remember(const SceneAsset& asset) -> bool;
    [[nodiscard]] auto identify(std::uint64_t resourceId) -> Result<AssetId>;

private:
    std::map<std::uint64_t, AssetId> _ids;
    std::uint64_t _nextId {1};
};

class SceneDocumentAdapter final
{
public:
    [[nodiscard]] static auto exportDocument(const Scene& scene) -> Result<SceneExport>;
    [[nodiscard]] static auto toDocument(const Scene& scene) -> Result<SceneDocument>;
    [[nodiscard]] static auto fromDocument(const SceneDocument& document, const SceneAssets& assets = {})
        -> Result<Scene>;
    [[nodiscard]] static auto validate(const SceneDocument& document) -> Result<void>;

private:
    [[nodiscard]] static auto exportState(const SceneState& scene) -> Result<SceneExport>;
    [[nodiscard]] static auto exportSceneResources(const SceneState& scene, SceneDocument document, AssetExport& assets)
        -> Result<SceneExport>;
    [[nodiscard]] static auto exportObjects(const SceneState& scene, AssetExport& assets)
        -> Result<std::vector<SceneObjectDocument>>;
    [[nodiscard]] static auto restoreObjects(const SceneDocument& document,
                                             const AssetLookup& lookup,
                                             SceneState& scene) -> Result<void>;
    [[nodiscard]] static auto restoreState(const SceneDocument& document, const AssetLookup& lookup, SceneState& state)
        -> Result<void>;
    [[nodiscard]] static auto restoreMaterials(const SceneDocument& document,
                                               const AssetLookup& lookup,
                                               SceneState& scene) -> Result<void>;
    [[nodiscard]] static auto toObjectDocument(const SceneState& scene, std::size_t index, AssetExport& assets)
        -> Result<SceneObjectDocument>;
};
}
