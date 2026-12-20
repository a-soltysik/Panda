// clang-format off
#include "vulkan/VulkanHpp.hpp" // IWYU pragma: keep
// clang-format on

#include "SceneAssetAccess.hpp"

#include <panda/resources/Mesh.hpp>
#include <panda/resources/Texture.hpp>
#include <utility>

#include "vulkan/resources/MeshResource.hpp"
#include "vulkan/resources/SceneAssetOrigin.hpp"
#include "vulkan/resources/TextureResource.hpp"

namespace panda::detail
{
auto SceneAssetAccess::getOrigin(const panda::resources::Mesh& mesh) -> const SceneAssetOrigin*
{
    const auto& resource = MeshResource::getResource(mesh);
    return resource && resource->_origin ? &*resource->_origin : nullptr;
}

auto SceneAssetAccess::getOrigin(const panda::resources::Texture& texture) -> const SceneAssetOrigin*
{
    const auto& resource = TextureResource::getResource(texture);
    return resource && resource->_origin ? &*resource->_origin : nullptr;
}

void SceneAssetAccess::setOrigin(const panda::resources::Mesh& mesh, SceneAssetOrigin origin)
{
    MeshResource::getResource(mesh)->_origin = std::move(origin);
}

void SceneAssetAccess::setOrigin(const panda::resources::Texture& texture, SceneAssetOrigin origin)
{
    TextureResource::getResource(texture)->_origin = std::move(origin);
}
}
