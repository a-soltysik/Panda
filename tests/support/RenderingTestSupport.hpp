#pragma once

#include <cstddef>
#include <cstdint>
#include <expected>
#include <glm/vec2.hpp>
#include <panda/Engine.hpp>
#include <panda/base/Error.hpp>
#include <panda/geometry/Geometry.hpp>
#include <panda/image/Rgba8Image.hpp>
#include <panda/rendering/OffscreenRenderer.hpp>
#include <panda/rendering/RenderView.hpp>
#include <panda/resources/Mesh.hpp>
#include <panda/resources/OffscreenTarget.hpp>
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
    panda::Mesh cube;
    panda::Mesh ground;
    panda::Mesh triangle;
    panda::Texture baseColorMap;
    panda::Texture metallicRoughnessMap;
    panda::Texture normalMap;
};

void verifyCompletion(const panda::Engine& context, panda::CompletionPoint point);

auto readRenderedImage(const panda::SubmissionManager& submissions,
                       const panda::OffscreenRenderer& renderer,
                       const panda::OffscreenTarget& target,
                       panda::CompletionPoint completion) -> panda::Result<panda::Rgba8Image>;

auto createTestTarget(const panda::Engine& context) -> panda::Result<panda::OffscreenTarget>;

void expectInvalidLight(const panda::Engine& context, const panda::OffscreenTarget& target, const panda::Light& light);

void expectInvalidPointLightData(const panda::Engine& context, const panda::OffscreenTarget& target);

void expectInvalidSpotLightData(const panda::Engine& context, const panda::OffscreenTarget& target);

auto createCompactTriangle(const panda::Engine& context) -> panda::Result<panda::Mesh>;

auto createSceneTexture(const panda::Engine& context, ::panda::PixelFormat format) -> panda::Result<panda::Texture>;

void expectInvalidEmissiveMap(const panda::Engine& context,
                              const panda::OffscreenTarget& target,
                              const panda::RenderCamera& camera,
                              const panda::Mesh& mesh,
                              const panda::Texture& texture);

void expectInvalidNormalMap(const panda::Engine& context,
                            const panda::OffscreenTarget& target,
                            const panda::RenderCamera& camera,
                            const panda::Mesh& mesh,
                            const panda::Texture& texture,
                            panda::MaterialModel model = panda::MaterialModel::Lit);

void expectInvalidOcclusionMap(const panda::Engine& context,
                               const panda::OffscreenTarget& target,
                               const panda::RenderCamera& camera,
                               const panda::Mesh& mesh,
                               const panda::Texture& texture,
                               panda::MaterialModel model = panda::MaterialModel::Lit);

auto finishSceneMeshUpload(const panda::Engine& context, panda::UploadBatch& batch) -> panda::Result<void>;

auto writeSceneNormalMap(panda::UploadBatch& batch, const panda::Texture& normalMap) -> panda::Result<void>;

auto writeSceneTextureMaps(panda::UploadBatch& batch, const SceneMeshes& meshes) -> panda::Result<void>;

auto uploadSceneMeshes(const panda::Engine& context,
                       const SceneMeshes& meshes,
                       const panda::Geometry& cubeGeometry,
                       const panda::Geometry& groundGeometry) -> panda::Result<void>;

auto createUploadedCubeGroundAndCompactTriangle(const panda::Engine& context) -> panda::Result<SceneMeshes>;

auto normalMapFallbackVertices(bool hasUv) -> std::span<const float>;

auto createNormalMapFallbackMesh(const panda::Engine& context, bool hasUv) -> panda::Result<panda::Mesh>;

auto makeTestCamera(glm::uvec2 extent) -> panda::Result<panda::RenderCamera>;

auto makeBlendDraws(const SceneMeshes& meshes) -> std::vector<panda::MeshDraw>;

auto makeFaceDraws(const SceneMeshes& meshes) -> std::vector<panda::MeshDraw>;

auto makeTexturedMaskDraw(const SceneMeshes& meshes) -> panda::MeshDraw;

auto makeUnlitMaskDraw(const SceneMeshes& meshes) -> panda::MeshDraw;

auto makeCubeAndGroundView(glm::uvec2 extent, const SceneMeshes& meshes) -> panda::Result<panda::RenderView>;

}
