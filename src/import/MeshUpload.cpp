#include <chrono>
#include <expected>
#include <panda/Engine.hpp>
#include <panda/Error.hpp>
#include <panda/geometry/Geometry.hpp>
#include <panda/import/Import.hpp>
#include <panda/resources/Mesh.hpp>
#include <panda/submission/CompletionPoint.hpp>
#include <panda/submission/SubmissionManager.hpp>
#include <utility>

#include "AssimpScene.hpp"
#include "SceneAssetAccess.hpp"
#include "vulkan/resources/SceneAssetOrigin.hpp"

namespace panda::import::detail
{
namespace
{
auto uploadGeometry(const panda::submission::SubmissionManager& submissions,
                    const panda::resources::Mesh& mesh,
                    const panda::geometry::Geometry& geometry) -> Result<void>
{
    auto batch = submissions.createUploadBatch();
    return batch.write(mesh, geometry)
        .and_then([&] {
            return batch.submit();
        })
        .and_then([&](auto point) {
            return submissions.waitCompletion(point, std::chrono::seconds {10});
        })
        .and_then([](panda::submission::WaitStatus status) -> Result<void> {
            if (status == panda::submission::WaitStatus::Completed)
            {
                return {};
            }
            return std::unexpected {makeError(ErrorCode::Timeout, "Scene mesh upload did not finish in time")};
        });
}

}

auto uploadModelMesh(const Engine& engine,
                     const panda::geometry::Geometry& geometry,
                     ::panda::detail::SceneAssetOrigin origin) -> Result<panda::resources::Mesh>
{
    return engine.getResourceManager().createMeshForGeometry(geometry).and_then([&](panda::resources::Mesh&& mesh) {
        return uploadGeometry(engine.getSubmissionManager(), mesh, geometry).transform([&] {
            ::panda::detail::SceneAssetAccess::setOrigin(mesh, std::move(origin));
            return std::move(mesh);
        });
    });
}

}
