#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <expected>
#include <optional>
#include <panda/Engine.hpp>
#include <panda/Error.hpp>
#include <panda/diagnostics/log/Logger.hpp>
#include <panda/geometry/VertexLayout.hpp>
#include <panda/rendering/FrameResult.hpp>
#include <panda/rendering/OffscreenTarget.hpp>
#include <panda/rendering/RenderView.hpp>
#include <panda/rendering/SampleCount.hpp>
#include <panda/resources/Mesh.hpp>
#include <panda/resources/PixelFormat.hpp>
#include <panda/resources/Texture.hpp>
#include <panda/submission/UploadBatch.hpp>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include "LogCapture.hpp"
#include "RenderingTestSupport.hpp"
#include "TestGeometry.hpp"

namespace rendering = panda::test::rendering;

namespace
{
class HeadlessRendererSystem : public testing::Test
{
protected:
    void TearDown() override
    {
        panda::test::expectNoLogErrors(records);
    }

    panda::test::LogRecords records;
    panda::test::ProcessSinkRegistration capture {records};
};
}

TEST_F(HeadlessRendererSystem, RendersSixtyFiveDirectionalLightsWithinConfiguredBudget)
{
    auto created = panda::Engine::create(
        {.applicationName = "Panda multi-light validation", .enableValidation = true, .maxLights = 65});
    if (!created && created.error().code == panda::ErrorCode::Unsupported)
    {
        GTEST_SKIP() << created.error().message;
    }
    ASSERT_TRUE(created.has_value()) << created.error().message;
    auto context = std::move(*created);
    auto target = rendering::createTestTarget(context);
    ASSERT_TRUE(target.has_value()) << target.error().message;
    auto meshes = rendering::createUploadedCubeGroundAndCompactTriangle(context);
    ASSERT_TRUE(meshes.has_value()) << meshes.error().message;
    auto view = rendering::makeCubeAndGroundView(rendering::renderExtent, *meshes);
    ASSERT_TRUE(view.has_value()) << view.error().message;
    view->lights.resize(65);

    const auto frame = context.getOffscreenRenderer().beginFrame(*target).and_then([&](auto&& frameScope) {
        return frameScope.render(*view);
    });

    ASSERT_TRUE(frame.has_value()) << frame.error().message;
    rendering::verifyCompletion(context, frame->submission->completion);
    view->lights.emplace_back();
    const auto overBudget = context.getOffscreenRenderer().beginFrame(*target).and_then([&](auto&& frameScope) {
        return frameScope.render(*view);
    });
    ASSERT_FALSE(overBudget.has_value());
    EXPECT_EQ(overBudget.error().code, panda::ErrorCode::ResourceExhausted);
}

TEST_F(HeadlessRendererSystem, RendersValidPointAndSpotLights)
{
    auto created = panda::Engine::create({.applicationName = "Panda local-light validation", .enableValidation = true});
    if (!created && created.error().code == panda::ErrorCode::Unsupported)
    {
        GTEST_SKIP() << created.error().message;
    }
    ASSERT_TRUE(created.has_value()) << created.error().message;
    auto context = std::move(*created);
    auto target = rendering::createTestTarget(context);
    ASSERT_TRUE(target.has_value()) << target.error().message;

    auto view = panda::rendering::RenderView {};
    view.lights.emplace_back(panda::rendering::PointLight {
        .position = {1.0F, 2.0F, 3.0F},
        .settings = {.rangeMeters = 8.0F, .shadow = panda::rendering::ShadowSettings {}}
    });
    auto frame = context.getOffscreenRenderer().beginFrame(*target).and_then([&](auto&& frameScope) {
        return frameScope.render(view);
    });
    ASSERT_TRUE(frame.has_value()) << frame.error().message;
    rendering::verifyCompletion(context, frame->submission->completion);

    view.lights.clear();
    view.lights.emplace_back(panda::rendering::SpotLight {
        .position = {1.0F, 2.0F, 3.0F},
        .settings = {.rangeMeters = 8.0F,
                     .innerConeAngleRadians = 0.2F,
                     .outerConeAngleRadians = 0.4F,
                     .shadow = panda::rendering::ShadowSettings {}}
    });
    frame = context.getOffscreenRenderer().beginFrame(*target).and_then([&](auto&& frameScope) {
        return frameScope.render(view);
    });
    ASSERT_TRUE(frame.has_value()) << frame.error().message;
    rendering::verifyCompletion(context, frame->submission->completion);
}

TEST_F(HeadlessRendererSystem, RejectsInvalidPointAndSpotLightData)
{
    auto created = panda::Engine::create({.applicationName = "Panda local-light validation", .enableValidation = true});
    if (!created && created.error().code == panda::ErrorCode::Unsupported)
    {
        GTEST_SKIP() << created.error().message;
    }
    ASSERT_TRUE(created.has_value()) << created.error().message;
    auto context = std::move(*created);
    auto target = rendering::createTestTarget(context);
    ASSERT_TRUE(target.has_value()) << target.error().message;

    rendering::expectInvalidPointLightData(context, *target);
    rendering::expectInvalidSpotLightData(context, *target);
}

TEST_F(HeadlessRendererSystem, RendersUnlitMeshWithZeroLightBudget)
{
    auto created = panda::Engine::create(
        {.applicationName = "Panda unlit zero-light rendering", .enableValidation = true, .maxLights = 0});
    if (!created && created.error().code == panda::ErrorCode::Unsupported)
    {
        GTEST_SKIP() << created.error().message;
    }
    ASSERT_TRUE(created.has_value()) << created.error().message;
    auto context = std::move(*created);
    auto target = rendering::createTestTarget(context);
    ASSERT_TRUE(target.has_value()) << target.error().message;
    const auto geometry = panda::test::makeTestTriangleGeometry();
    auto mesh = context.getResourceManager().createMeshForGeometry(geometry);
    ASSERT_TRUE(mesh.has_value()) << mesh.error().message;
    auto batch = context.getSubmissionManager().createUploadBatch();
    ASSERT_TRUE(batch.write(*mesh, geometry));
    ASSERT_TRUE(rendering::finishSceneMeshUpload(context, batch));
    const auto camera = rendering::makeTestCamera(rendering::renderExtent);
    ASSERT_TRUE(camera.has_value()) << camera.error().message;
    auto view = panda::rendering::RenderView {.camera = *camera,
                                              .lights = {},
                                              .meshes = {},
                                              .environment = {},
                                              .skybox = {},
                                              .proceduralDraws = {}};
    auto draw = panda::rendering::MeshDraw {.mesh = *mesh, .shaderResources = {}};
    draw.material.model = panda::rendering::MaterialModel::Unlit;
    view.meshes.push_back(draw);

    const auto frame = context.getOffscreenRenderer().beginFrame(*target).and_then([&](auto&& frameScope) {
        return frameScope.render(view);
    });

    ASSERT_TRUE(frame.has_value()) << frame.error().message;
    rendering::verifyCompletion(context, frame->submission->completion);
    view.meshes.front().material.model = panda::rendering::MaterialModel::Lit;
    view.lights.emplace_back();
    const auto overBudget = context.getOffscreenRenderer().beginFrame(*target).and_then([&](auto&& frameScope) {
        return frameScope.render(view);
    });
    ASSERT_FALSE(overBudget.has_value());
    EXPECT_EQ(overBudget.error().code, panda::ErrorCode::ResourceExhausted);
}

TEST_F(HeadlessRendererSystem, RetainsTextureAfterApplicationReleasesItUntilFrameCompletion)
{
    {
        auto created =
            panda::Engine::create({.applicationName = "Panda texture retention smoke", .enableValidation = true});
        if (!created && created.error().code == panda::ErrorCode::Unsupported)
        {
            GTEST_SKIP() << created.error().message;
        }
        ASSERT_TRUE(created.has_value()) << created.error().message;
        auto context = std::move(*created);
        auto target = rendering::createTestTarget(context);
        ASSERT_TRUE(target.has_value()) << target.error().message;
        auto meshes = rendering::createUploadedCubeGroundAndCompactTriangle(context);
        if (!meshes && meshes.error().code == panda::ErrorCode::Unsupported)
        {
            GTEST_SKIP() << meshes.error().message;
        }
        ASSERT_TRUE(meshes.has_value()) << meshes.error().message;
        auto texture = rendering::createSceneTexture(context, ::panda::resources::PixelFormat::Rgba8Unorm);
        ASSERT_TRUE(texture.has_value()) << texture.error().message;
        auto batch = context.getSubmissionManager().createUploadBatch();
        static constexpr auto pixels = std::array {std::byte {0xff},
                                                   std::byte {0x80},
                                                   std::byte {0x40},
                                                   std::byte {0xff},
                                                   std::byte {0xff},
                                                   std::byte {0x80},
                                                   std::byte {0x40},
                                                   std::byte {0xff},
                                                   std::byte {0xff},
                                                   std::byte {0x80},
                                                   std::byte {0x40},
                                                   std::byte {0xff},
                                                   std::byte {0xff},
                                                   std::byte {0x80},
                                                   std::byte {0x40},
                                                   std::byte {0xff}};
        ASSERT_TRUE(batch.write(*texture, pixels));
        ASSERT_TRUE(rendering::finishSceneMeshUpload(context, batch));

        const auto camera = rendering::makeTestCamera(rendering::renderExtent);
        ASSERT_TRUE(camera.has_value()) << camera.error().message;
        auto view = panda::rendering::RenderView {.camera = *camera,
                                                  .lights = {panda::rendering::DirectionalLight {}},
                                                  .meshes = {},
                                                  .environment = {},
                                                  .skybox = {},
                                                  .proceduralDraws = {}};
        auto draw = panda::rendering::MeshDraw {.mesh = meshes->cube, .shaderResources = {}};
        draw.material.normalTexture = *texture;
        view.meshes.push_back(draw);

        const auto frame = context.getOffscreenRenderer().beginFrame(*target).and_then([&](auto&& frameScope) {
            return frameScope.render(view);
        });
        ASSERT_TRUE(frame.has_value()) << frame.error().message;
        *texture = panda::resources::Texture {};
        view.meshes.clear();
        rendering::verifyCompletion(context, frame->submission->completion);
    }
}

TEST_F(HeadlessRendererSystem, RendersNormalMapsAndFallsBackWithoutUvOrTangents)
{
    auto created = panda::Engine::create({.applicationName = "Panda normal map smoke", .enableValidation = true});
    if (!created && created.error().code == panda::ErrorCode::Unsupported)
    {
        GTEST_SKIP() << created.error().message;
    }
    ASSERT_TRUE(created.has_value()) << created.error().message;
    auto context = std::move(*created);
    auto target = rendering::createTestTarget(context);
    ASSERT_TRUE(target.has_value()) << target.error().message;
    auto meshes = rendering::createUploadedCubeGroundAndCompactTriangle(context);
    ASSERT_TRUE(meshes.has_value()) << meshes.error().message;
    auto view = rendering::makeCubeAndGroundView(rendering::renderExtent, *meshes);
    ASSERT_TRUE(view.has_value()) << view.error().message;
    rendering::expectInvalidNormalMap(context,
                                      *target,
                                      view->camera,
                                      meshes->cube,
                                      meshes->normalMap,
                                      panda::rendering::MaterialModel::Unlit);
    auto srgbNormalMap = rendering::createSceneTexture(context, ::panda::resources::PixelFormat::Rgba8Srgb);
    ASSERT_TRUE(srgbNormalMap.has_value()) << srgbNormalMap.error().message;
    rendering::expectInvalidNormalMap(context, *target, view->camera, meshes->cube, *srgbNormalMap);
    auto unuploadedNormalMap = rendering::createSceneTexture(context, ::panda::resources::PixelFormat::Rgba8Unorm);
    ASSERT_TRUE(unuploadedNormalMap.has_value()) << unuploadedNormalMap.error().message;
    rendering::expectInvalidNormalMap(context, *target, view->camera, meshes->cube, *unuploadedNormalMap);
    auto noUvMesh = rendering::createNormalMapFallbackMesh(context, false);
    ASSERT_TRUE(noUvMesh.has_value()) << noUvMesh.error().message;
    auto noTangentMesh = rendering::createNormalMapFallbackMesh(context, true);
    ASSERT_TRUE(noTangentMesh.has_value()) << noTangentMesh.error().message;
    auto normalMappedDraw = panda::rendering::MeshDraw {};
    normalMappedDraw.mesh = meshes->cube;
    normalMappedDraw.material.normalTexture = meshes->normalMap;
    view->meshes.push_back(normalMappedDraw);
    auto noUvDraw = panda::rendering::MeshDraw {};
    noUvDraw.mesh = *noUvMesh;
    noUvDraw.material.normalTexture = meshes->normalMap;
    view->meshes.push_back(noUvDraw);
    auto noTangentDraw = panda::rendering::MeshDraw {};
    noTangentDraw.mesh = *noTangentMesh;
    noTangentDraw.material.normalTexture = meshes->normalMap;
    view->meshes.push_back(noTangentDraw);

    const auto frame = context.getOffscreenRenderer().beginFrame(*target).and_then([&](auto&& frameScope) {
        return frameScope.render(*view);
    });

    ASSERT_TRUE(frame.has_value()) << frame.error().message;
    ASSERT_TRUE(frame->presentation);
    EXPECT_EQ(*frame->presentation, panda::rendering::PresentationStatus::NotApplicable);
    rendering::verifyCompletion(context, frame->submission->completion);
    const auto missingUvWarning = std::ranges::find_if(records.entries, [](const auto& entry) {
        return entry.level == panda::log::Level::Warning && entry.message.find("no TexCoord0") != std::string::npos;
    });
    EXPECT_NE(missingUvWarning, records.entries.end());
    const auto missingTangentWarning = std::ranges::find_if(records.entries, [](const auto& entry) {
        return entry.level == panda::log::Level::Warning && entry.message.find("no Tangent") != std::string::npos;
    });
    EXPECT_NE(missingTangentWarning, records.entries.end());
}

TEST_F(HeadlessRendererSystem, RendersBlendedAndMaskedAlphaFaceModesAndReflectedMeshesWithoutValidationErrors)
{
    {
        auto created = panda::Engine::create({.applicationName = "Panda mesh render smoke", .enableValidation = true});
        if (!created && created.error().code == panda::ErrorCode::Unsupported)
        {
            GTEST_SKIP() << created.error().message;
        }
        ASSERT_TRUE(created.has_value()) << created.error().message;
        auto context = std::move(*created);
        auto target = rendering::createTestTarget(context);
        ASSERT_TRUE(target.has_value()) << target.error().message;
        auto meshes = rendering::createUploadedCubeGroundAndCompactTriangle(context);
        if (!meshes && meshes.error().code == panda::ErrorCode::Unsupported)
        {
            GTEST_SKIP() << meshes.error().message;
        }
        ASSERT_TRUE(meshes.has_value()) << meshes.error().message;
        auto view = rendering::makeCubeAndGroundView(rendering::renderExtent, *meshes);
        ASSERT_TRUE(view.has_value()) << view.error().message;
        auto baseColorDraw = panda::rendering::MeshDraw {};
        baseColorDraw.mesh = meshes->cube;
        baseColorDraw.material.baseColorTexture = meshes->baseColorMap;
        view->meshes.push_back(baseColorDraw);
        auto metallicRoughnessDraw = panda::rendering::MeshDraw {};
        metallicRoughnessDraw.mesh = meshes->cube;
        metallicRoughnessDraw.material.metallicRoughnessTexture = meshes->metallicRoughnessMap;
        metallicRoughnessDraw.material.metallic = 0.75F;
        metallicRoughnessDraw.material.roughness = 0.8F;
        view->meshes.push_back(metallicRoughnessDraw);
        auto occlusionDraw = panda::rendering::MeshDraw {.mesh = meshes->cube, .shaderResources = {}};
        occlusionDraw.material.occlusionTexture = meshes->metallicRoughnessMap;
        occlusionDraw.material.occlusionStrength = 0.75F;
        view->meshes.push_back(occlusionDraw);
        auto litEmissiveDraw = panda::rendering::MeshDraw {.mesh = meshes->cube, .shaderResources = {}};
        litEmissiveDraw.material.emissiveTexture = meshes->baseColorMap;
        litEmissiveDraw.material.emissive = {1.0F, 0.8F, 0.3F};
        view->meshes.push_back(litEmissiveDraw);
        auto unlitEmissiveDraw = panda::rendering::MeshDraw {.mesh = meshes->cube, .shaderResources = {}};
        unlitEmissiveDraw.material.model = panda::rendering::MaterialModel::Unlit;
        unlitEmissiveDraw.material.emissiveTexture = meshes->baseColorMap;
        unlitEmissiveDraw.material.emissive = {1.0F, 0.8F, 0.3F};
        view->meshes.push_back(unlitEmissiveDraw);
        auto missingUvView = panda::rendering::RenderView {.camera = view->camera,
                                                           .lights = {panda::rendering::DirectionalLight {}},
                                                           .meshes = {},
                                                           .environment = {},
                                                           .skybox = {},
                                                           .proceduralDraws = {}};
        auto missingUvDraw = panda::rendering::MeshDraw {};
        missingUvDraw.mesh = meshes->triangle;
        missingUvDraw.material.model = panda::rendering::MaterialModel::Unlit;
        missingUvDraw.material.baseColorTexture = meshes->baseColorMap;
        missingUvView.meshes.push_back(missingUvDraw);
        const auto missingUvResult =
            context.getOffscreenRenderer().beginFrame(*target).and_then([&](auto&& frameScope) {
                return frameScope.render(missingUvView);
            });
        ASSERT_FALSE(missingUvResult.has_value());
        EXPECT_EQ(missingUvResult.error().code, panda::ErrorCode::InvalidArgument);

        auto uvlessLitMesh = context.getResourceManager().createMesh({
            .vertexCount = 3,
            .vertexStrideBytes = 24,
            .indices = std::nullopt,
            .attributes = {{.semantic = panda::geometry::VertexAttributeSemantic::Position,
                            .format = panda::geometry::VertexAttributeFormat::Float3,
                            .offsetBytes = 0},
                           {.semantic = panda::geometry::VertexAttributeSemantic::Normal,
                            .format = panda::geometry::VertexAttributeFormat::Float3,
                            .offsetBytes = 12}}
        });
        ASSERT_TRUE(uvlessLitMesh.has_value()) << uvlessLitMesh.error().message;
        rendering::expectInvalidEmissiveMap(context, *target, view->camera, *uvlessLitMesh, meshes->baseColorMap);
        rendering::expectInvalidOcclusionMap(context,
                                             *target,
                                             view->camera,
                                             *uvlessLitMesh,
                                             meshes->metallicRoughnessMap);
        auto missingUvMrView = panda::rendering::RenderView {.camera = view->camera,
                                                             .lights = {panda::rendering::DirectionalLight {}},
                                                             .meshes = {},
                                                             .environment = {},
                                                             .skybox = {},
                                                             .proceduralDraws = {}};
        auto missingUvMrDraw = panda::rendering::MeshDraw {};
        missingUvMrDraw.mesh = *uvlessLitMesh;
        missingUvMrDraw.material.metallicRoughnessTexture = meshes->metallicRoughnessMap;
        missingUvMrView.meshes.push_back(missingUvMrDraw);
        const auto missingUvMrResult =
            context.getOffscreenRenderer().beginFrame(*target).and_then([&](auto&& frameScope) {
                return frameScope.render(missingUvMrView);
            });
        ASSERT_FALSE(missingUvMrResult.has_value());
        EXPECT_EQ(missingUvMrResult.error().code, panda::ErrorCode::InvalidArgument);

        auto unlitMrView = panda::rendering::RenderView {.camera = view->camera,
                                                         .lights = {panda::rendering::DirectionalLight {}},
                                                         .meshes = {},
                                                         .environment = {},
                                                         .skybox = {},
                                                         .proceduralDraws = {}};
        auto unlitMrDraw = panda::rendering::MeshDraw {};
        unlitMrDraw.mesh = meshes->cube;
        unlitMrDraw.material.model = panda::rendering::MaterialModel::Unlit;
        unlitMrDraw.material.metallicRoughnessTexture = meshes->metallicRoughnessMap;
        unlitMrView.meshes.push_back(unlitMrDraw);
        const auto unlitMrResult = context.getOffscreenRenderer().beginFrame(*target).and_then([&](auto&& frameScope) {
            return frameScope.render(unlitMrView);
        });
        ASSERT_FALSE(unlitMrResult.has_value());
        EXPECT_EQ(unlitMrResult.error().code, panda::ErrorCode::InvalidArgument);
        rendering::expectInvalidOcclusionMap(context,
                                             *target,
                                             view->camera,
                                             meshes->cube,
                                             meshes->metallicRoughnessMap,
                                             panda::rendering::MaterialModel::Unlit);
        rendering::expectInvalidOcclusionMap(context, *target, view->camera, meshes->cube, meshes->baseColorMap);

        auto linearMap = context.getResourceManager().createTexture({
            .extent = glm::uvec2 {1, 1},
            .format = ::panda::resources::PixelFormat::Rgba8Unorm,
            .usage =
                ::panda::resources::TextureUsage::TransferDestination | ::panda::resources::TextureUsage::Sampled
        });
        ASSERT_TRUE(linearMap.has_value()) << linearMap.error().message;
        rendering::expectInvalidEmissiveMap(context, *target, view->camera, meshes->cube, *linearMap);
        auto linearMapView = panda::rendering::RenderView {.camera = view->camera,
                                                           .lights = {panda::rendering::DirectionalLight {}},
                                                           .meshes = {},
                                                           .environment = {},
                                                           .skybox = {},
                                                           .proceduralDraws = {}};
        auto linearBaseColorDraw = panda::rendering::MeshDraw {};
        linearBaseColorDraw.mesh = meshes->cube;
        linearBaseColorDraw.material.baseColorTexture = *linearMap;
        linearMapView.meshes.push_back(linearBaseColorDraw);
        const auto linearMapResult =
            context.getOffscreenRenderer().beginFrame(*target).and_then([&](auto&& frameScope) {
                return frameScope.render(linearMapView);
            });
        ASSERT_FALSE(linearMapResult.has_value());
        EXPECT_EQ(linearMapResult.error().code, panda::ErrorCode::InvalidArgument);

        auto srgbMetallicRoughnessMap = context.getResourceManager().createTexture({
            .extent = glm::uvec2 {1, 1},
            .format = ::panda::resources::PixelFormat::Rgba8Srgb,
            .usage =
                ::panda::resources::TextureUsage::TransferDestination | ::panda::resources::TextureUsage::Sampled
        });
        ASSERT_TRUE(srgbMetallicRoughnessMap.has_value()) << srgbMetallicRoughnessMap.error().message;
        auto srgbMrView = panda::rendering::RenderView {.camera = view->camera,
                                                        .lights = {panda::rendering::DirectionalLight {}},
                                                        .meshes = {},
                                                        .environment = {},
                                                        .skybox = {},
                                                        .proceduralDraws = {}};
        auto srgbMrDraw = panda::rendering::MeshDraw {};
        srgbMrDraw.mesh = meshes->cube;
        srgbMrDraw.material.metallicRoughnessTexture = *srgbMetallicRoughnessMap;
        srgbMrView.meshes.push_back(srgbMrDraw);
        const auto srgbMrResult = context.getOffscreenRenderer().beginFrame(*target).and_then([&](auto&& frameScope) {
            return frameScope.render(srgbMrView);
        });
        ASSERT_FALSE(srgbMrResult.has_value());
        EXPECT_EQ(srgbMrResult.error().code, panda::ErrorCode::InvalidArgument);

        auto unuploadedMap = context.getResourceManager().createTexture({
            .extent = glm::uvec2 {1, 1},
            .format = ::panda::resources::PixelFormat::Rgba8Srgb,
            .usage =
                ::panda::resources::TextureUsage::TransferDestination | ::panda::resources::TextureUsage::Sampled
        });
        ASSERT_TRUE(unuploadedMap.has_value()) << unuploadedMap.error().message;
        rendering::expectInvalidEmissiveMap(context, *target, view->camera, meshes->cube, *unuploadedMap);
        auto unuploadedMapView = panda::rendering::RenderView {.camera = view->camera,
                                                               .lights = {panda::rendering::DirectionalLight {}},
                                                               .meshes = {},
                                                               .environment = {},
                                                               .skybox = {},
                                                               .proceduralDraws = {}};
        auto unuploadedBaseColorDraw = panda::rendering::MeshDraw {};
        unuploadedBaseColorDraw.mesh = meshes->cube;
        unuploadedBaseColorDraw.material.baseColorTexture = *unuploadedMap;
        unuploadedMapView.meshes.push_back(unuploadedBaseColorDraw);
        const auto unuploadedMapResult =
            context.getOffscreenRenderer().beginFrame(*target).and_then([&](auto&& frameScope) {
                return frameScope.render(unuploadedMapView);
            });
        ASSERT_FALSE(unuploadedMapResult.has_value());
        EXPECT_EQ(unuploadedMapResult.error().code, panda::ErrorCode::InvalidArgument);

        auto unuploadedMrMap = context.getResourceManager().createTexture({
            .extent = glm::uvec2 {1, 1},
            .format = ::panda::resources::PixelFormat::Rgba8Unorm,
            .usage =
                ::panda::resources::TextureUsage::TransferDestination | ::panda::resources::TextureUsage::Sampled
        });
        ASSERT_TRUE(unuploadedMrMap.has_value()) << unuploadedMrMap.error().message;
        rendering::expectInvalidOcclusionMap(context, *target, view->camera, meshes->cube, *unuploadedMrMap);
        auto unuploadedMrView = panda::rendering::RenderView {.camera = view->camera,
                                                              .lights = {panda::rendering::DirectionalLight {}},
                                                              .meshes = {},
                                                              .environment = {},
                                                              .skybox = {},
                                                              .proceduralDraws = {}};
        auto unuploadedMrDraw = panda::rendering::MeshDraw {};
        unuploadedMrDraw.mesh = meshes->cube;
        unuploadedMrDraw.material.metallicRoughnessTexture = *unuploadedMrMap;
        unuploadedMrView.meshes.push_back(unuploadedMrDraw);
        const auto unuploadedMrResult =
            context.getOffscreenRenderer().beginFrame(*target).and_then([&](auto&& frameScope) {
                return frameScope.render(unuploadedMrView);
            });
        ASSERT_FALSE(unuploadedMrResult.has_value());
        EXPECT_EQ(unuploadedMrResult.error().code, panda::ErrorCode::InvalidArgument);

        auto negativeEmissiveView = panda::rendering::RenderView {.camera = view->camera,
                                                                  .lights = {panda::rendering::DirectionalLight {}},
                                                                  .meshes = {},
                                                                  .environment = {},
                                                                  .skybox = {},
                                                                  .proceduralDraws = {}};
        auto negativeEmissiveDraw = panda::rendering::MeshDraw {.mesh = meshes->cube, .shaderResources = {}};
        negativeEmissiveDraw.material.emissive = {-1.0F, 0.0F, 0.0F};
        negativeEmissiveView.meshes.push_back(negativeEmissiveDraw);
        const auto negativeEmissiveResult =
            context.getOffscreenRenderer().beginFrame(*target).and_then([&](auto&& frameScope) {
                return frameScope.render(negativeEmissiveView);
            });
        ASSERT_FALSE(negativeEmissiveResult.has_value());
        EXPECT_EQ(negativeEmissiveResult.error().code, panda::ErrorCode::InvalidArgument);
        const auto frame = context.getOffscreenRenderer().beginFrame(*target).and_then([&](auto&& frameScope) {
            return frameScope.render(*view);
        });
        ASSERT_TRUE(frame.has_value()) << frame.error().message;
        ASSERT_TRUE(frame->presentation);
        EXPECT_EQ(*frame->presentation, panda::rendering::PresentationStatus::NotApplicable);
        EXPECT_TRUE(frame->submission->effectiveSampleCount == panda::rendering::SampleCount::One ||
                    frame->submission->effectiveSampleCount == panda::rendering::SampleCount::Two ||
                    frame->submission->effectiveSampleCount == panda::rendering::SampleCount::Four);
        view->meshes.clear();
        rendering::verifyCompletion(context, frame->submission->completion);
    }
    const auto unusedVertexAttributeWarning = std::ranges::find_if(records.entries, [](const auto& entry) {
        return entry.level == panda::log::Level::Warning &&
               entry.message.find("Vertex attribute at location") != std::string::npos &&
               entry.message.find("not consumed by vertex shader") != std::string::npos;
    });
    EXPECT_EQ(unusedVertexAttributeWarning, records.entries.end())
        << (unusedVertexAttributeWarning == records.entries.end() ? "" : unusedVertexAttributeWarning->message);
}
