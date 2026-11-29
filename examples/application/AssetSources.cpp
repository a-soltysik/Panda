#include "AssetSources.hpp"

#include <chrono>
#include <expected>
#include <panda/Engine.hpp>
#include <panda/base/Error.hpp>
#include <panda/diagnostics/Assert.hpp>
#include <panda/geometry/Cube.hpp>
#include <panda/resources/Mesh.hpp>
#include <panda/scene/Scene.hpp>
#include <panda/submission/CompletionPoint.hpp>
#include <panda/submission/SubmissionManager.hpp>
#include <variant>
#include <vector>

#include "SceneJson.hpp"

namespace panda::application
{
namespace
{
constexpr auto cubeSource = "builtin/cube";
}

auto uploadCube(const Engine& engine) -> Mesh
{
    const auto geometry = createCubeGeometry();
    auto mesh = expect(engine.getResourceManager().createMeshFromGeometry(geometry), "Create the cube mesh");
    auto upload = expect(engine.getSubmissionManager().createUploadBatch(), "Create the upload batch");
    expect(upload.write(mesh, geometry), "Stage the cube geometry");
    const auto completion = expect(upload.submit(), "Submit the cube upload");
    const auto status =
        expect(engine.getSubmissionManager().wait(completion, std::chrono::seconds {10}), "Wait for the cube upload");
    expect(status == WaitStatus::Completed, "Cube upload did not finish in time");
    return mesh;
}

auto loadAssets(const Engine& engine, const std::vector<AssetDocument>& sources) -> Result<scene::SceneAssets>
{
    auto assets = scene::SceneAssets {};
    for (const auto& source : sources)
    {
        if (source.type != "mesh" || source.source != cubeSource)
        {
            return std::unexpected {makeError(ErrorCode::Unsupported, "Unknown asset source: " + source.source)};
        }
        assets.push_back({.id = source.id, .resource = uploadCube(engine)});
    }
    return assets;
}

auto describeAssets(const scene::SceneAssets& assets) -> Result<std::vector<AssetDocument>>
{
    auto sources = std::vector<AssetDocument> {};
    for (const auto& asset : assets)
    {
        // shortcut: the app only creates cube meshes, record their origins when other sources are added
        if (!std::holds_alternative<Mesh>(asset.resource))
        {
            return std::unexpected {makeError(ErrorCode::NotSerializable, "The application can only save cube meshes")};
        }
        sources.push_back({.id = asset.id, .type = "mesh", .source = cubeSource});
    }
    return sources;
}
}
