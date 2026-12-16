#include "RenderingTestSupport.hpp"

#include <gtest/gtest.h>

#include <array>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <expected>
#include <glm/ext/matrix_transform.hpp>
#include <glm/gtc/constants.hpp>
#include <glm/trigonometric.hpp>
#include <limits>
#include <optional>
#include <panda/Engine.hpp>
#include <panda/base/Error.hpp>
#include <panda/geometry/Geometry.hpp>
#include <panda/geometry/VertexLayout.hpp>
#include <panda/rendering/Camera.hpp>
#include <panda/rendering/OffscreenRenderer.hpp>
#include <panda/rendering/RenderView.hpp>
#include <panda/resources/Mesh.hpp>
#include <panda/resources/OffscreenTarget.hpp>
#include <panda/resources/PixelFormat.hpp>
#include <panda/resources/Texture.hpp>
#include <panda/submission/CompletionPoint.hpp>
#include <panda/submission/UploadBatch.hpp>
#include <span>
#include <utility>
#include <vector>

#include "TestGeometry.hpp"

namespace panda::test::rendering
{
void verifyCompletion(const panda::Engine& context, panda::CompletionPoint point)
{
    EXPECT_TRUE(point.isValid());
    const auto completed = context.getSubmissionManager().waitCompletion(point, std::chrono::seconds {10});
    ASSERT_TRUE(completed);
    EXPECT_EQ(*completed, panda::WaitStatus::Completed);
    const auto polled = context.getSubmissionManager().pollCompletion(point);
    ASSERT_TRUE(polled);
    EXPECT_TRUE(*polled);
}

auto readRenderedImage(const panda::SubmissionManager& submissions,
                       const panda::OffscreenRenderer& renderer,
                       const panda::OffscreenTarget& target,
                       panda::CompletionPoint completion) -> panda::Result<panda::ImageReadback>
{
    auto request = renderer.beginReadback(target, completion);
    if (!request)
    {
        return std::unexpected {request.error()};
    }
    const auto waited = submissions.waitCompletion(request->getCompletionPoint(), std::chrono::seconds {10});
    if (!waited)
    {
        return std::unexpected {waited.error()};
    }
    if (*waited == panda::WaitStatus::Timeout)
    {
        return std::unexpected {panda::makeError(panda::ErrorCode::Timeout, "Test image readback timed out")};
    }
    auto image = request->tryRead();
    if (!image)
    {
        return std::unexpected {image.error()};
    }
    if (!*image)
    {
        return std::unexpected {panda::makeError(panda::ErrorCode::Timeout, "Test image readback is not ready")};
    }
    return std::move(**image);
}

auto createTestTarget(const panda::Engine& context) -> panda::Result<panda::OffscreenTarget>
{
    return context.getResourceManager().createOffscreenTarget({.extent = renderExtent});
}

void expectInvalidLight(const panda::Engine& context, const panda::OffscreenTarget& target, const panda::Light& light)
{
    auto view = panda::RenderView {};
    view.lights.push_back(light);
    const auto result = context.getOffscreenRenderer().beginFrame(target).and_then([&](auto&& frameScope) {
        return frameScope.render(view);
    });
    ASSERT_FALSE(result.has_value());
    EXPECT_EQ(result.error().code, panda::ErrorCode::InvalidArgument);
}

void expectInvalidPointLightData(const panda::Engine& context, const panda::OffscreenTarget& target)
{
    const auto infinity = std::numeric_limits<float>::infinity();
    const auto nan = std::numeric_limits<float>::quiet_NaN();
    expectInvalidLight(context,
                       target,
                       panda::PointLight {
                           .position = {infinity, 0.0F, 0.0F},
                           .range = 8.0F,
                           .shadow = {}
    });
    expectInvalidLight(context,
                       target,
                       panda::PointLight {
                           .color = {infinity, 1.0F, 1.0F},
                           .range = 8.0F,
                           .shadow = {}
    });
    expectInvalidLight(context, target, panda::PointLight {.intensity = infinity, .range = 8.0F, .shadow = {}});
    expectInvalidLight(context, target, panda::PointLight {.intensity = -1.0F, .range = 8.0F, .shadow = {}});
    expectInvalidLight(context,
                       target,
                       panda::PointLight {
                           .color = {-1.0F, 1.0F, 1.0F},
                           .range = 8.0F,
                           .shadow = {}
    });
    expectInvalidLight(context,
                       target,
                       panda::PointLight {
                           .color = {1.0F, -1.0F, 1.0F},
                           .range = 8.0F,
                           .shadow = {}
    });
    expectInvalidLight(context,
                       target,
                       panda::PointLight {
                           .color = {1.0F, 1.0F, -1.0F},
                           .range = 8.0F,
                           .shadow = {}
    });
    expectInvalidLight(context, target, panda::PointLight {.range = nan, .shadow = {}});
    expectInvalidLight(context, target, panda::PointLight {.range = 0.0F, .shadow = {}});
}

void expectInvalidSpotLightData(const panda::Engine& context, const panda::OffscreenTarget& target)
{
    const auto infinity = std::numeric_limits<float>::infinity();
    const auto nan = std::numeric_limits<float>::quiet_NaN();
    expectInvalidLight(context, target, panda::SpotLight {.direction = {}, .range = 8.0F, .shadow = {}});
    expectInvalidLight(context,
                       target,
                       panda::SpotLight {
                           .direction = {infinity, 0.0F, 0.0F},
                           .range = 8.0F,
                           .shadow = {}
    });
    expectInvalidLight(context, target, panda::SpotLight {.range = 8.0F, .innerConeAngleRadians = nan, .shadow = {}});
    expectInvalidLight(context,
                       target,
                       panda::SpotLight {.range = 8.0F, .outerConeAngleRadians = infinity, .shadow = {}});
    expectInvalidLight(
        context,
        target,
        panda::SpotLight {.range = 8.0F, .innerConeAngleRadians = -0.1F, .outerConeAngleRadians = 0.4F, .shadow = {}});
    expectInvalidLight(
        context,
        target,
        panda::SpotLight {.range = 8.0F, .innerConeAngleRadians = 0.4F, .outerConeAngleRadians = 0.4F, .shadow = {}});
    expectInvalidLight(context,
                       target,
                       panda::SpotLight {.range = 8.0F,
                                         .innerConeAngleRadians = 0.2F,
                                         .outerConeAngleRadians = glm::half_pi<float>() + 0.1F,
                                         .shadow = {}});
    expectInvalidLight(context,
                       target,
                       panda::SpotLight {.range = 8.0F,
                                         .innerConeAngleRadians = 0.01F,
                                         .outerConeAngleRadians = std::nextafter(0.01F, 1.0F),
                                         .shadow = {}});
}

auto createCompactTriangle(const panda::Engine& context) -> panda::Result<panda::Mesh>
{
    return context.getResourceManager().createMesh({
        .vertexCount = 3,
        .vertexStride = 28,
        .indices = std::nullopt,
        .attributes = {{.semantic = panda::VertexAttributeSemantic::Position,
                        .format = panda::VertexAttributeFormat::Float3,
                        .offset = 0},
                       {.semantic = panda::VertexAttributeSemantic::Color,
                        .format = panda::VertexAttributeFormat::Float4,
                        .offset = 12}}
    });
}

auto createSceneTexture(const panda::Engine& context, ::panda::PixelFormat format) -> panda::Result<panda::Texture>
{
    return context.getResourceManager().createTexture({
        .extent = glm::uvec2 {2, 2},
        .format = format,
        .usage = ::panda::TextureUsage::TransferDestination | ::panda::TextureUsage::Sampled
    });
}

void expectInvalidEmissiveMap(const panda::Engine& context,
                              const panda::OffscreenTarget& target,
                              const panda::RenderCamera& camera,
                              const panda::Mesh& mesh,
                              const panda::Texture& texture)
{
    auto view = panda::RenderView {.camera = camera,
                                   .lights = {panda::DirectionalLight {}},
                                   .meshes = {},
                                   .environment = {},
                                   .skybox = {},
                                   .proceduralDraws = {}};
    auto draw = panda::MeshDraw {.mesh = mesh, .shaderResources = {}};
    draw.material.emissiveTexture = texture;
    draw.material.emissive = {1.0F, 1.0F, 1.0F};
    view.meshes.push_back(draw);
    const auto result = context.getOffscreenRenderer().beginFrame(target).and_then([&](auto&& frameScope) {
        return frameScope.render(view);
    });
    ASSERT_FALSE(result.has_value());
    EXPECT_EQ(result.error().code, panda::ErrorCode::InvalidArgument);
}

void expectInvalidNormalMap(const panda::Engine& context,
                            const panda::OffscreenTarget& target,
                            const panda::RenderCamera& camera,
                            const panda::Mesh& mesh,
                            const panda::Texture& texture,
                            panda::MaterialModel model)
{
    auto view = panda::RenderView {.camera = camera,
                                   .lights = {panda::DirectionalLight {}},
                                   .meshes = {},
                                   .environment = {},
                                   .skybox = {},
                                   .proceduralDraws = {}};
    auto draw = panda::MeshDraw {.mesh = mesh, .shaderResources = {}};
    draw.material.model = model;
    draw.material.normalTexture = texture;
    view.meshes.push_back(draw);
    const auto result = context.getOffscreenRenderer().beginFrame(target).and_then([&](auto&& frameScope) {
        return frameScope.render(view);
    });
    ASSERT_FALSE(result.has_value());
    EXPECT_EQ(result.error().code, panda::ErrorCode::InvalidArgument);
}

void expectInvalidOcclusionMap(const panda::Engine& context,
                               const panda::OffscreenTarget& target,
                               const panda::RenderCamera& camera,
                               const panda::Mesh& mesh,
                               const panda::Texture& texture,
                               panda::MaterialModel model)
{
    auto view = panda::RenderView {.camera = camera,
                                   .lights = {panda::DirectionalLight {}},
                                   .meshes = {},
                                   .environment = {},
                                   .skybox = {},
                                   .proceduralDraws = {}};
    auto draw = panda::MeshDraw {.mesh = mesh, .shaderResources = {}};
    draw.material.model = model;
    draw.material.occlusionTexture = texture;
    view.meshes.push_back(draw);
    const auto result = context.getOffscreenRenderer().beginFrame(target).and_then([&](auto&& frameScope) {
        return frameScope.render(view);
    });
    ASSERT_FALSE(result.has_value());
    EXPECT_EQ(result.error().code, panda::ErrorCode::InvalidArgument);
}

auto finishSceneMeshUpload(const panda::Engine& context, panda::UploadBatch& batch) -> panda::Result<void>
{
    const auto completion = batch.submit();
    if (!completion)
    {
        return std::unexpected {completion.error()};
    }
    const auto waited = context.getSubmissionManager().waitCompletion(*completion, std::chrono::seconds {10});
    if (!waited)
    {
        return std::unexpected {waited.error()};
    }
    if (*waited != panda::WaitStatus::Completed)
    {
        return std::unexpected {panda::makeError(panda::ErrorCode::Timeout, "Scene mesh upload did not complete")};
    }
    return {};
}

auto writeSceneNormalMap(panda::UploadBatch& batch, const panda::Texture& normalMap) -> panda::Result<void>
{
    static constexpr auto pixels = std::array {std::byte {0x80},
                                               std::byte {0x80},
                                               std::byte {0xff},
                                               std::byte {0xff},
                                               std::byte {0x80},
                                               std::byte {0x80},
                                               std::byte {0xff},
                                               std::byte {0xff},
                                               std::byte {0x80},
                                               std::byte {0x80},
                                               std::byte {0xff},
                                               std::byte {0xff},
                                               std::byte {0x80},
                                               std::byte {0x80},
                                               std::byte {0xff},
                                               std::byte {0xff}};
    return batch.write(normalMap, pixels);
}

auto writeSceneTextureMaps(panda::UploadBatch& batch, const SceneMeshes& meshes) -> panda::Result<void>
{
    static constexpr auto baseColorPixels = std::array {std::byte {0xff},
                                                        std::byte {0x20},
                                                        std::byte {0x20},
                                                        std::byte {0xff},
                                                        std::byte {0x20},
                                                        std::byte {0xff},
                                                        std::byte {0x20},
                                                        std::byte {0x00},
                                                        std::byte {0x20},
                                                        std::byte {0x20},
                                                        std::byte {0xff},
                                                        std::byte {0xff},
                                                        std::byte {0xff},
                                                        std::byte {0xff},
                                                        std::byte {0xff},
                                                        std::byte {0x00}};
    if (const auto written = batch.write(meshes.baseColorMap, baseColorPixels); !written)
    {
        return std::unexpected {written.error()};
    }
    static constexpr auto metallicRoughnessPixels = std::array {std::byte {0xff},
                                                                std::byte {0x80},
                                                                std::byte {0x40},
                                                                std::byte {0xff},
                                                                std::byte {0xff},
                                                                std::byte {0x40},
                                                                std::byte {0xc0},
                                                                std::byte {0xff},
                                                                std::byte {0xff},
                                                                std::byte {0x80},
                                                                std::byte {0x80},
                                                                std::byte {0xff},
                                                                std::byte {0xff},
                                                                std::byte {0xff},
                                                                std::byte {0xff},
                                                                std::byte {0xff}};
    if (const auto written = batch.write(meshes.metallicRoughnessMap, metallicRoughnessPixels); !written)
    {
        return std::unexpected {written.error()};
    }
    return writeSceneNormalMap(batch, meshes.normalMap);
}

auto uploadSceneMeshes(const panda::Engine& context,
                       const SceneMeshes& meshes,
                       const panda::Geometry& cubeGeometry,
                       const panda::Geometry& groundGeometry) -> panda::Result<void>
{
    static constexpr auto triangleVertices =
        std::array {-0.5F, -0.5F, 0.0F, 1.0F, 0.2F, 0.2F, 1.0F, 0.5F, -0.5F, 0.0F, 0.2F,
                    1.0F,  0.2F,  1.0F, 0.0F, 0.5F, 0.0F, 0.2F, 0.2F, 1.0F,  0.0F};
    auto batch = context.getSubmissionManager().createUploadBatch();
    if (const auto written = batch.write(meshes.cube, cubeGeometry); !written)
    {
        return std::unexpected {written.error()};
    }
    if (const auto written = batch.write(meshes.ground, groundGeometry); !written)
    {
        return std::unexpected {written.error()};
    }
    if (const auto written = batch.write(meshes.triangle, std::as_bytes(std::span {triangleVertices})); !written)
    {
        return std::unexpected {written.error()};
    }
    if (const auto written = writeSceneTextureMaps(batch, meshes); !written)
    {
        return std::unexpected {written.error()};
    }
    return finishSceneMeshUpload(context, batch);
}

auto createUploadedCubeGroundAndCompactTriangle(const panda::Engine& context) -> panda::Result<SceneMeshes>
{
    const auto cubeGeometry = panda::test::makeTestTriangleGeometry();
    const auto groundGeometry = panda::test::makeTestTriangleGeometry();
    auto cube = context.getResourceManager().createMeshFromGeometry(cubeGeometry);
    if (!cube)
    {
        return std::unexpected {cube.error()};
    }
    auto ground = context.getResourceManager().createMeshFromGeometry(groundGeometry);
    if (!ground)
    {
        return std::unexpected {ground.error()};
    }
    auto triangle = createCompactTriangle(context);
    if (!triangle)
    {
        return std::unexpected {triangle.error()};
    }
    auto baseColorMap = createSceneTexture(context, ::panda::PixelFormat::Rgba8Srgb);
    if (!baseColorMap)
    {
        return std::unexpected {baseColorMap.error()};
    }
    auto metallicRoughnessMap = createSceneTexture(context, ::panda::PixelFormat::Rgba8Unorm);
    if (!metallicRoughnessMap)
    {
        return std::unexpected {metallicRoughnessMap.error()};
    }
    auto normalMap = createSceneTexture(context, ::panda::PixelFormat::Rgba8Unorm);
    if (!normalMap)
    {
        return std::unexpected {normalMap.error()};
    }
    auto meshes = SceneMeshes {.cube = std::move(*cube),
                               .ground = std::move(*ground),
                               .triangle = std::move(*triangle),
                               .baseColorMap = std::move(*baseColorMap),
                               .metallicRoughnessMap = std::move(*metallicRoughnessMap),
                               .normalMap = std::move(*normalMap)};
    if (const auto uploaded = uploadSceneMeshes(context, meshes, cubeGeometry, groundGeometry); !uploaded)
    {
        return std::unexpected {uploaded.error()};
    }
    return meshes;
}

auto normalMapFallbackVertices(bool hasUv) -> std::span<const float>
{
    static constexpr auto withUv =
        std::array {-0.5F, -0.5F, 0.0F, 0.0F, 0.0F, 1.0F, 0.0F, 0.0F, 0.5F, -0.5F, 0.0F, 0.0F,
                    0.0F,  1.0F,  1.0F, 0.0F, 0.0F, 0.5F, 0.0F, 0.0F, 0.0F, 1.0F,  0.5F, 1.0F};
    static constexpr auto withoutUv = std::array {-0.5F,
                                                  -0.5F,
                                                  0.0F,
                                                  0.0F,
                                                  0.0F,
                                                  1.0F,
                                                  0.5F,
                                                  -0.5F,
                                                  0.0F,
                                                  0.0F,
                                                  0.0F,
                                                  1.0F,
                                                  0.0F,
                                                  0.5F,
                                                  0.0F,
                                                  0.0F,
                                                  0.0F,
                                                  1.0F};
    return hasUv ? std::span<const float> {withUv} : std::span<const float> {withoutUv};
}

auto createNormalMapFallbackMesh(const panda::Engine& context, bool hasUv) -> panda::Result<panda::Mesh>
{
    auto attributes = std::vector<panda::VertexAttribute> {
        {.semantic = panda::VertexAttributeSemantic::Position, .format = panda::VertexAttributeFormat::Float3},
        {.semantic = panda::VertexAttributeSemantic::Normal,
         .format = panda::VertexAttributeFormat::Float3,
         .offset = 12}
    };
    if (hasUv)
    {
        attributes.push_back({.semantic = panda::VertexAttributeSemantic::TexCoord0,
                              .format = panda::VertexAttributeFormat::Float2,
                              .offset = 24});
    }
    auto mesh = context.getResourceManager().createMesh(
        {.vertexCount = 3, .vertexStride = hasUv ? 32U : 24U, .indices = std::nullopt, .attributes = attributes});
    if (!mesh)
    {
        return std::unexpected {mesh.error()};
    }
    auto batch = context.getSubmissionManager().createUploadBatch();
    if (const auto written = batch.write(*mesh, std::as_bytes(normalMapFallbackVertices(hasUv))); !written)
    {
        return std::unexpected {written.error()};
    }
    if (const auto uploaded = finishSceneMeshUpload(context, batch); !uploaded)
    {
        return std::unexpected {uploaded.error()};
    }
    return std::move(*mesh);
}

auto makeTestCamera(glm::uvec2 extent) -> panda::Result<panda::RenderCamera>
{
    const auto aspectRatio = static_cast<float>(extent.x) / static_cast<float>(extent.y);
    return panda::createPerspectiveCamera({
        .position = {3.0F, 2.5F, 4.0F},
        .target = {},
        .up = {0, 1, 0},
        .verticalFieldOfViewRadians = glm::radians(50.0F),
        .aspectRatio = aspectRatio,
        .nearPlane = 0.1F,
        .farPlane = 100.0F
    });
}

auto makeBlendDraws(const SceneMeshes& meshes) -> std::vector<panda::MeshDraw>
{
    auto first = panda::MeshDraw {};
    first.mesh = meshes.cube;
    first.instances.front().modelMatrix = glm::translate(glm::mat4 {1.0F}, glm::vec3 {0.0F, 0.0F, 0.5F});
    first.material.baseColor = {1.0F, 1.0F, 1.0F, 0.5F};
    first.material.alphaMode = panda::AlphaMode::Blend;
    auto second = panda::MeshDraw {};
    second.mesh = meshes.cube;
    second.instances.front().modelMatrix = glm::translate(glm::mat4 {1.0F}, glm::vec3 {0.0F, 0.0F, 0.2F});
    second.material.baseColor = {0.8F, 0.5F, 1.0F, 0.5F};
    second.material.alphaMode = panda::AlphaMode::Blend;
    return {first, second};
}

auto makeFaceDraws(const SceneMeshes& meshes) -> std::vector<panda::MeshDraw>
{
    const auto reflectedModel = glm::scale(glm::mat4 {1.0F}, glm::vec3 {-1.0F, 1.0F, 1.0F});
    auto frontFaceOnly = panda::MeshDraw {};
    frontFaceOnly.mesh = meshes.cube;
    frontFaceOnly.instances.front().modelMatrix = glm::translate(glm::mat4 {1.0F}, glm::vec3 {-1.5F, 0.0F, 0.0F});
    frontFaceOnly.material.renderFace = panda::RenderFace::Back;
    auto bothFaces = panda::MeshDraw {};
    bothFaces.mesh = meshes.cube;
    bothFaces.instances.front().modelMatrix =
        glm::scale(glm::translate(glm::mat4 {1.0F}, glm::vec3 {1.5F, 0.0F, 0.0F}), glm::vec3 {-1.0F, 1.0F, 1.0F});
    bothFaces.material.renderFace = panda::RenderFace::Both;
    auto reflectedBackFaceOnly = panda::MeshDraw {};
    reflectedBackFaceOnly.mesh = meshes.cube;
    reflectedBackFaceOnly.instances.front().modelMatrix = glm::translate(reflectedModel, glm::vec3 {0.0F, 0.0F, -1.5F});
    reflectedBackFaceOnly.material.renderFace = panda::RenderFace::Back;
    return {
        frontFaceOnly,
        bothFaces,
        panda::MeshDraw {.mesh = meshes.cube,
                         .instances = {panda::MeshInstance {.modelMatrix = reflectedModel}},
                         .shaderResources = {}},
        reflectedBackFaceOnly
    };
}

auto makeTexturedMaskDraw(const SceneMeshes& meshes) -> panda::MeshDraw
{
    auto draw = panda::MeshDraw {};
    draw.mesh = meshes.cube;
    draw.instances.front().modelMatrix = glm::translate(glm::mat4 {1.0F}, glm::vec3 {1.5F, 0.0F, -1.5F});
    draw.material.baseColorTexture = meshes.baseColorMap;
    draw.material.metallicRoughnessTexture = meshes.metallicRoughnessMap;
    draw.material.metallic = 0.75F;
    draw.material.roughness = 0.8F;
    draw.material.renderFace = panda::RenderFace::Both;
    draw.material.alphaMode = panda::AlphaMode::Mask;
    return draw;
}

auto makeUnlitMaskDraw(const SceneMeshes& meshes) -> panda::MeshDraw
{
    auto draw = panda::MeshDraw {};
    draw.mesh = meshes.triangle;
    draw.instances.front().modelMatrix = glm::translate(glm::mat4 {1.0F}, glm::vec3 {-1.5F, -0.25F, 0.0F});
    draw.material.model = panda::MaterialModel::Unlit;
    draw.material.alphaMode = panda::AlphaMode::Mask;
    return draw;
}

auto makeCubeAndGroundView(glm::uvec2 extent, const SceneMeshes& meshes) -> panda::Result<panda::RenderView>
{
    const auto camera = makeTestCamera(extent);
    if (!camera)
    {
        return std::unexpected {camera.error()};
    }
    const auto groundTransform =
        glm::scale(glm::translate(glm::mat4 {1.0F}, glm::vec3 {0.0F, -0.5F, 0.0F}), glm::vec3 {10.0F, 1.0F, 10.0F});
    auto view = panda::RenderView {};
    view.camera = *camera;
    view.lights.emplace_back();
    view.meshes = {
        panda::MeshDraw {
                         .mesh = meshes.ground,
                         .instances = {panda::MeshInstance {.modelMatrix = groundTransform, .tint = {0.65F, 0.67F, 0.7F, 1.0F}}},
                         .shaderResources = {}},
        panda::MeshDraw {.mesh = meshes.cube, .shaderResources = {}}
    };
    auto blendDraws = makeBlendDraws(meshes);
    view.meshes.insert(view.meshes.end(), blendDraws.begin(), blendDraws.end());
    auto faceDraws = makeFaceDraws(meshes);
    view.meshes.insert(view.meshes.end(), faceDraws.begin(), faceDraws.end());
    view.meshes.push_back(makeTexturedMaskDraw(meshes));
    view.meshes.push_back(makeUnlitMaskDraw(meshes));
    return view;
}

}
