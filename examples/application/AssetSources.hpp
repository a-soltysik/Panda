#pragma once

#include "SceneJson.hpp"

namespace panda
{
class Engine;
}

namespace panda::application
{
[[nodiscard]] auto uploadCube(const Engine& engine) -> Mesh;
[[nodiscard]] auto loadAssets(const Engine& engine, const std::vector<AssetDocument>& sources)
    -> Result<scene::SceneAssets>;
[[nodiscard]] auto describeAssets(const scene::SceneAssets& assets) -> Result<std::vector<AssetDocument>>;
}
