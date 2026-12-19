#include <expected>
#include <map>
#include <memory>
#include <new>
#include <optional>
#include <panda/base/Error.hpp>
#include <panda/diagnostics/Assert.hpp>
#include <panda/import/Importer.hpp>
#include <panda/scene/Entity.hpp>
#include <panda/scene/Scene.hpp>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "SceneState.hpp"

namespace panda::import
{
namespace
{
struct Instantiation
{
    const ImportedAsset& asset;
    scene::Scene& scene;
    std::map<std::string, std::vector<scene::Entity>> objects;
    std::map<std::string, scene::MaterialId> materials;
};

auto addMesh(Instantiation& build, const scene::Entity& entity, std::string_view selector) -> Result<void>
{
    const auto* mesh = build.asset.findMesh(selector);
    if (mesh == nullptr)
    {
        return std::unexpected {makeError(ErrorCode::InvalidArgument, "Missing imported mesh")};
    }
    const auto material = build.materials.find(mesh->materialSelector);
    if (material == build.materials.end())
    {
        return std::unexpected {makeError(ErrorCode::InvalidArgument, "Missing imported material")};
    }
    return build.scene.setMesh(entity, scene::MeshComponent {.mesh = mesh->mesh, .materialId = material->second});
}

auto addEntity(scene::Scene& scene, const ImportedNode& node, const std::optional<scene::Entity>& parent)
    -> Result<scene::Entity>
{
    return scene.createEntity({.name = node.name, .localTransform = node.localTransform}).and_then([&](auto entity) {
        return scene.setParent(entity, parent).transform([&] {
            return entity;
        });
    });
}

auto addNodeMeshes(Instantiation& build, const ImportedNode& node, const scene::Entity& entity) -> Result<void>
{
    for (const auto& selector : node.meshSelectors)
    {
        const auto meshEntity =
            node.meshSelectors.size() == 1
                ? Result<scene::Entity> {entity}
                : addEntity(build.scene, ImportedNode {.name = selector, .meshSelectors = {}, .children = {}}, entity);
        if (!meshEntity)
        {
            return std::unexpected {meshEntity.error()};
        }
        if (auto attached = addMesh(build, *meshEntity, selector); !attached)
        {
            return attached;
        }
        build.objects[selector].push_back(*meshEntity);
    }
    return {};
}

auto addNodeContent(Instantiation& build, const ImportedNode& node, const std::optional<scene::Entity>& parent)
    -> Result<scene::Entity>
{
    return addEntity(build.scene, node, parent).and_then([&](scene::Entity&& entity) {
        return addNodeMeshes(build, node, entity).transform([&] {
            return std::move(entity);
        });
    });
}

// NOLINTNEXTLINE(misc-no-recursion) Instantiation checks the depth before descending.
auto addNode(Instantiation& build,
             const ImportedNode& node,
             const std::optional<scene::Entity>& parent,
             unsigned int depth = 0) -> Result<scene::Entity>
{
    if (depth == 128)
    {
        return std::unexpected {makeError(ErrorCode::InvalidArgument, "Imported node hierarchy is too deep")};
    }
    auto entity = addNodeContent(build, node, parent);
    if (!entity)
    {
        return entity;
    }
    for (const auto& child : node.children)
    {
        if (auto added = addNode(build, child, *entity, depth + 1); !added)
        {
            return added;
        }
    }
    return entity;
}

auto registerMaterials(Instantiation& build) -> Result<void>
{
    for (const auto& material : build.asset.getMaterials())
    {
        const auto id = build.scene.createMaterial(material.material);
        if (!id)
        {
            return std::unexpected {id.error()};
        }
        if (!build.materials.emplace(material.selector, *id).second)
        {
            return std::unexpected {makeError(ErrorCode::InvalidArgument, "Duplicate imported material selector")};
        }
    }
    return {};
}

auto publishInstance(std::unique_ptr<scene::detail::SceneState>& target,
                     std::unique_ptr<scene::detail::SceneState> candidate,
                     scene::Entity root,
                     Instantiation& build) -> Result<ImportedInstance>
{
    auto objects = std::vector<std::pair<std::string, std::vector<scene::Entity>>> {};
    objects.reserve(build.objects.size());
    for (auto& [selector, entities] : build.objects)
    {
        objects.emplace_back(selector, std::move(entities));
    }
    auto materials = std::vector<std::pair<std::string, scene::MaterialId>> {};
    materials.reserve(build.materials.size());
    for (const auto& [selector, id] : build.materials)
    {
        materials.emplace_back(selector, id);
    }
    auto result = Result<ImportedInstance> {std::in_place, std::move(root), std::move(objects), std::move(materials)};
    target = std::move(candidate);
    return result;
}
}

auto ImportedAsset::instantiate(scene::Scene& target, std::optional<scene::Entity> parent) const
    -> Result<ImportedInstance>
{
    if (parent && !target.isAlive(*parent))
    {
        return std::unexpected {makeError(ErrorCode::InvalidArgument, "Import parent is not alive in this scene")};
    }
    try
    {
        auto candidate = scene::Scene {};
        candidate._state = std::make_unique<scene::detail::SceneState>(
            expect(target._state, "Cannot instantiate into a moved-from Scene"));
        auto build = Instantiation {.asset = *this, .scene = candidate, .objects = {}, .materials = {}};
        if (const auto registered = registerMaterials(build); !registered)
        {
            return std::unexpected {registered.error()};
        }
        auto entity = addNode(build, root, parent);
        if (!entity)
        {
            return std::unexpected {entity.error()};
        }
        return publishInstance(target._state, std::move(candidate._state), std::move(*entity), build);
    }
    catch (const std::bad_alloc&)
    {
        return std::unexpected {makeError(ErrorCode::ResourceExhausted, "Could not allocate imported scene data")};
    }
    catch (const std::length_error&)
    {
        return std::unexpected {makeError(ErrorCode::ResourceExhausted, "Imported scene data is too large")};
    }
}
}
