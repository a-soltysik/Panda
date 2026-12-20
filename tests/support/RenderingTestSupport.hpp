#pragma once

#include <cstddef>
#include <cstdint>
#include <expected>
#include <glm/vec2.hpp>
#include <panda/Engine.hpp>
#include <panda/Error.hpp>
#include <panda/geometry/Geometry.hpp>
#include <panda/image/Rgba8Image.hpp>
#include <panda/rendering/OffscreenRenderer.hpp>
#include <panda/rendering/OffscreenTarget.hpp>
#include <panda/rendering/RenderView.hpp>
#include <panda/resources/Mesh.hpp>
#include <panda/resources/PixelFormat.hpp>
#include <panda/resources/Texture.hpp>
#include <panda/submission/CompletionPoint.hpp>
#include <panda/submission/UploadBatch.hpp>
#include <span>
#include <vector>

namespace panda::test::rendering
{
inline constexpr glm::uvec2 renderExtent {160, 120};

struct SceneMeshes
{
    panda::resources::Mesh cube;
    panda::resources::Mesh ground;
    panda::resources::Mesh triangle;
    panda::resources::Texture baseColorMap;
    panda::resources::Texture metallicRoughnessMap;
    panda::resources::Texture normalMap;
};

void verifyCompletion(const panda::Engine& context, panda::submission::CompletionPoint point);

auto readRenderedImage(const panda::submission::SubmissionManager& submissions,
                       const panda::rendering::OffscreenRenderer& renderer,
                       const panda::rendering::OffscreenTarget& target,
                       panda::submission::CompletionPoint completion) -> panda::Result<panda::image::Rgba8Image>;

auto createTestTarget(const panda::Engine& context) -> panda::Result<panda::rendering::OffscreenTarget>;

void expectInvalidLight(const panda::Engine& context,
                        const panda::rendering::OffscreenTarget& target,
                        const panda::rendering::Light& light);

void expectInvalidPointLightData(const panda::Engine& context, const panda::rendering::OffscreenTarget& target);

void expectInvalidSpotLightData(const panda::Engine& context, const panda::rendering::OffscreenTarget& target);

auto createCompactTriangle(const panda::Engine& context) -> panda::Result<panda::resources::Mesh>;

auto createSceneTexture(const panda::Engine& context, panda::resources::PixelFormat format)
    -> panda::Result<panda::resources::Texture>;

void expectInvalidEmissiveMap(const panda::Engine& context,
                              const panda::rendering::OffscreenTarget& target,
                              const panda::rendering::RenderCamera& camera,
                              const panda::resources::Mesh& mesh,
                              const panda::resources::Texture& texture);

void expectInvalidNormalMap(const panda::Engine& context,
                            const panda::rendering::OffscreenTarget& target,
                            const panda::rendering::RenderCamera& camera,
                            const panda::resources::Mesh& mesh,
                            const panda::resources::Texture& texture,
                            panda::rendering::MaterialModel model = panda::rendering::MaterialModel::Lit);

void expectInvalidOcclusionMap(const panda::Engine& context,
                               const panda::rendering::OffscreenTarget& target,
                               const panda::rendering::RenderCamera& camera,
                               const panda::resources::Mesh& mesh,
                               const panda::resources::Texture& texture,
                               panda::rendering::MaterialModel model = panda::rendering::MaterialModel::Lit);

auto finishSceneMeshUpload(const panda::Engine& context, panda::submission::UploadBatch& batch) -> panda::Result<void>;

auto writeSceneNormalMap(panda::submission::UploadBatch& batch, const panda::resources::Texture& normalMap)
    -> panda::Result<void>;

auto writeSceneTextureMaps(panda::submission::UploadBatch& batch, const SceneMeshes& meshes) -> panda::Result<void>;

auto uploadSceneMeshes(const panda::Engine& context,
                       const SceneMeshes& meshes,
                       const panda::geometry::Geometry& cubeGeometry,
                       const panda::geometry::Geometry& groundGeometry) -> panda::Result<void>;

auto createUploadedCubeGroundAndCompactTriangle(const panda::Engine& context) -> panda::Result<SceneMeshes>;

auto normalMapFallbackVertices(bool hasUv) -> std::span<const float>;

auto createNormalMapFallbackMesh(const panda::Engine& context, bool hasUv) -> panda::Result<panda::resources::Mesh>;

auto makeTestCamera(glm::uvec2 extent) -> panda::Result<panda::rendering::RenderCamera>;

auto makeBlendDraws(const SceneMeshes& meshes) -> std::vector<panda::rendering::MeshDraw>;

auto makeFaceDraws(const SceneMeshes& meshes) -> std::vector<panda::rendering::MeshDraw>;

auto makeTexturedMaskDraw(const SceneMeshes& meshes) -> panda::rendering::MeshDraw;

auto makeUnlitMaskDraw(const SceneMeshes& meshes) -> panda::rendering::MeshDraw;

auto makeCubeAndGroundView(glm::uvec2 extent, const SceneMeshes& meshes) -> panda::Result<panda::rendering::RenderView>;

}
