#pragma once

#include <panda/resources/Mesh.hpp>
#include <panda/resources/Texture.hpp>

#include "vulkan/resources/SceneAssetOrigin.hpp"

namespace panda::detail
{
class SceneAssetAccess final
{
public:
    [[nodiscard]] static auto getOrigin(const Mesh& mesh) -> const SceneAssetOrigin*;
    [[nodiscard]] static auto getOrigin(const Texture& texture) -> const SceneAssetOrigin*;
    static void setOrigin(const Mesh& mesh, SceneAssetOrigin origin);
    static void setOrigin(const Texture& texture, SceneAssetOrigin origin);
};
}
