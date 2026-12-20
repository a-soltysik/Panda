#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <optional>
#include <panda/Engine.hpp>
#include <panda/Error.hpp>
#include <panda/diagnostics/Assert.hpp>
#include <panda/geometry/Cube.hpp>
#include <panda/import/Import.hpp>
#include <panda/rendering/Camera.hpp>
#include <panda/rendering/RenderView.hpp>
#include <panda/rendering/SampleCount.hpp>
#include <panda/resources/PixelFormat.hpp>
#include <panda/resources/Texture.hpp>
#include <panda/scene/Scene.hpp>
#include <panda/scene/io/SceneFile.hpp>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <variant>
#include <vector>

#include "LogCapture.hpp"
#include "RenderingTestSupport.hpp"
#include "TemporaryDirectory.hpp"
#include "resources/TextureResource.hpp"

namespace
{
class SceneFileIOSystem : public testing::Test
{
protected:
    void SetUp() override
    {
        auto engine = panda::Engine::create({.applicationName = "Panda scene files", .enableValidation = true});
        if (!engine && engine.error().code == panda::ErrorCode::Unsupported)
        {
            GTEST_SKIP() << engine.error().message;
        }
        ASSERT_TRUE(engine) << engine.error().message;
        _engine.emplace(std::move(*engine));
    }

    void TearDown() override
    {
        _engine.reset();
        panda::test::expectNoLogErrors(_records);
    }

    auto engine() -> panda::Engine&
    {
        return panda::expect(_engine, "Scene file test requires an Engine");
    }

    const panda::test::TemporaryDirectory folder;
    const std::filesystem::path fixtures {std::filesystem::path {__FILE__}.parent_path() / "fixtures"};

private:
    std::optional<panda::Engine> _engine;
    panda::test::LogRecords _records;
    panda::test::ProcessSinkRegistration _capture {_records};
};

void expectSampler(const panda::import::ImportedAsset& model,
                   std::string_view selector,
                   const panda::resources::TextureSamplerDesc& expected,
                   std::uint32_t mipLevels)
{
    const auto* texture = model.findTexture(selector);
    ASSERT_NE(texture, nullptr);
    ASSERT_EQ(texture->texture.getMipLevels(), mipLevels);
    const auto& sampler = panda::detail::TextureResource::getResource(texture->texture)->getSamplerDescription();
    ASSERT_TRUE(sampler);
    EXPECT_EQ(std::tie(sampler->minFilter,
                       sampler->magFilter,
                       sampler->mipmapFilter,
                       sampler->addressModeU,
                       sampler->addressModeV),
              std::tie(expected.minFilter,
                       expected.magFilter,
                       expected.mipmapFilter,
                       expected.addressModeU,
                       expected.addressModeV));
}

void expectImportedTriangle(const panda::Engine& engine,
                            const std::filesystem::path& fixtures,
                            const std::filesystem::path& file)
{
    const auto model = panda::import::loadModel(engine, fixtures, file, {.retainCpuMesh = true});
    ASSERT_TRUE(model) << model.error().message;
    ASSERT_TRUE(model->getWarnings().empty());
    ASSERT_EQ(model->getMeshes().size(), 1U);
    ASSERT_TRUE(model->getMeshes().front().cpuGeometry);
    EXPECT_EQ(model->getMeshes().front().cpuGeometry->vertices.size(), 3U);
    ASSERT_TRUE(std::holds_alternative<std::vector<std::uint32_t>>(model->getMeshes().front().cpuGeometry->indices));
    EXPECT_EQ(std::get<std::vector<std::uint32_t>>(model->getMeshes().front().cpuGeometry->indices).size(), 3U);
}

}

TEST_F(SceneFileIOSystem, ImportsFbxTriangle)
{
    expectImportedTriangle(engine(), fixtures, "portable-triangle.fbx");
}

TEST_F(SceneFileIOSystem, ReportsMissingModelWithFilesystemDetail)
{
    const auto model = panda::import::loadModel(engine(), fixtures, "missing-model.obj");
    ASSERT_FALSE(model);
    EXPECT_EQ(model.error().code, panda::ErrorCode::InvalidArgument);
    ASSERT_TRUE(model.error().native);
    EXPECT_NE(model.error().native->code, 0);
    EXPECT_NE(model.error().message.find("Could not resolve asset source"), std::string::npos);
}

TEST_F(SceneFileIOSystem, ImportsStlTriangle)
{
    expectImportedTriangle(engine(), fixtures, "portable-triangle.stl");
}

TEST_F(SceneFileIOSystem, ImportsPlyTriangle)
{
    expectImportedTriangle(engine(), fixtures, "portable-triangle.ply");
}

TEST_F(SceneFileIOSystem, ImportedGltfDoubleSidedMaterialRendersFromBothSides)
{
    const auto model = panda::import::loadModel(engine(), fixtures, "material-culling.gltf");
    ASSERT_TRUE(model) << model.error().message;
    ASSERT_EQ(model->getMeshes().size(), 1U);
    const auto* material = model->findMaterial(model->getMeshes().front().materialSelector);
    ASSERT_NE(material, nullptr);
    EXPECT_EQ(material->material.renderFace, panda::rendering::RenderFace::Both);
    EXPECT_GT(material->material.emissive.r, 0.9F);

    const auto target = engine().getResourceManager().createOffscreenTarget({
        .extent = {32, 32}
    });
    ASSERT_TRUE(target);
    auto view = panda::rendering::RenderView {
        .camera = {},
        .lights = {},
        .meshes = {{.mesh = model->getMeshes().front().mesh, .material = material->material, .shaderResources = {}}},
        .environment = {},
        .skybox = {},
        .proceduralDraws = {}};
    view.requestedSampleCount = panda::rendering::SampleCount::One;
    view.backgroundColor = {};

    const auto renderCenter = [&]() -> panda::Result<std::array<std::uint8_t, 4>> {
        const auto frame = engine().getOffscreenRenderer().beginFrame(*target).and_then([&](auto&& frameScope) {
            return frameScope.render(view);
        });
        if (!frame)
        {
            return std::unexpected {frame.error()};
        }
        const auto readback = panda::test::rendering::readRenderedImage(engine().getSubmissionManager(),
                                                                        engine().getOffscreenRenderer(),
                                                                        *target,
                                                                        frame->submission->completion);
        if (!readback)
        {
            return std::unexpected {readback.error()};
        }
        const auto offset = (((readback->extent.y / 2U) * readback->extent.x) + (readback->extent.x / 2U)) * 4U;
        return std::array {readback->rgba.at(offset),
                           readback->rgba.at(offset + 1U),
                           readback->rgba.at(offset + 2U),
                           readback->rgba.at(offset + 3U)};
    };

    auto frontOnlyVisibility = std::array<bool, 2> {};
    for (const auto& [index, side] : std::array {
             std::pair {0U, -3.0F},
             std::pair {1U, 3.0F }
    })
    {
        view.meshes.front().material = material->material;
        const auto camera = panda::rendering::createRenderCamera({
            .position = {0.0F, 0.0F, side},
            .target = {},
            .up = {0.0F, 1.0F, 0.0F},
            .aspectRatio = 1.0F,
            .lens = panda::rendering::PerspectiveLens {.verticalFieldOfViewRadians = 1.04719755F,
                         .nearPlane = 0.1F,
                         .farPlane = 10.0F}
        });
        ASSERT_TRUE(camera) << camera.error().message;
        view.camera = *camera;
        const auto pixel = renderCenter();
        ASSERT_TRUE(pixel) << pixel.error().message;
        EXPECT_GT(pixel->at(0), 20U);
        EXPECT_LT(pixel->at(1), 20U);

        view.meshes.front().material.renderFace = panda::rendering::RenderFace::Front;
        const auto frontOnlyPixel = renderCenter();
        ASSERT_TRUE(frontOnlyPixel) << frontOnlyPixel.error().message;
        frontOnlyVisibility.at(index) = frontOnlyPixel->at(0) > 20U;
    }
    EXPECT_NE(frontOnlyVisibility.at(0), frontOnlyVisibility.at(1));
}

TEST_F(SceneFileIOSystem, RestoresTwoGlbMeshesAndAnEditedMaterial)
{
    const auto path = folder.getPath() / "scene.json";
    const auto model = folder.getPath() / "portable-scene.glb";
    ASSERT_TRUE(std::filesystem::copy_file(fixtures / "portable-scene.json", path));
    ASSERT_TRUE(std::filesystem::copy_file(fixtures / "portable-scene.glb", model));
    const auto scene = panda::scene::io::loadScene(engine(), path);
    ASSERT_TRUE(scene) << scene.error().message;
    const auto documentId = scene->getDocumentId();
    EXPECT_FLOAT_EQ(scene->getSettings().environmentIntensity, 1.0F);
    const auto body = scene->findEntity(panda::scene::ObjectId {10});
    const auto wheel = scene->findEntity(panda::scene::ObjectId {20});
    ASSERT_TRUE(body);
    ASSERT_TRUE(wheel);
    ASSERT_TRUE(scene->getObjectId(*body));
    EXPECT_EQ(*scene->getObjectId(*body), panda::scene::ObjectId {10});
    const auto parent = scene->getParent(*wheel);
    ASSERT_TRUE(parent);
    EXPECT_EQ(*parent, body);
    const auto material = scene->getMaterial(panda::scene::studioMaterialId);
    ASSERT_TRUE(material);
    EXPECT_FLOAT_EQ(material->baseColor.x, 0.25F);
    EXPECT_EQ(material->baseColorTexture.getFormat(), panda::resources::PixelFormat::Rgba8Srgb);
    EXPECT_EQ(material->baseColorTexture.getMipLevels(), 2U);
    const auto copy = folder.getPath() / "copy.json";
    ASSERT_TRUE(panda::scene::io::saveScene(*scene, copy));
    const auto restored = panda::scene::io::loadScene(engine(), copy);
    ASSERT_TRUE(restored) << restored.error().message;
    EXPECT_EQ(restored->getDocumentId(), documentId);
    const auto restoredBody = restored->findEntity(panda::scene::ObjectId {10});
    ASSERT_TRUE(restoredBody);
    ASSERT_TRUE(restored->getObjectId(*restoredBody));
    EXPECT_EQ(*restored->getObjectId(*restoredBody), panda::scene::ObjectId {10});
    ASSERT_TRUE(std::filesystem::remove(model));
    EXPECT_FALSE(panda::scene::io::loadScene(engine(), copy));
}

TEST_F(SceneFileIOSystem, SavesAndRestoresEnvironmentIntensity)
{
    auto scene = panda::scene::Scene {};
    auto settings = scene.getSettings();
    settings.environmentIntensity = 2.5F;
    settings.screenSpaceOcclusionEnabled = false;
    ASSERT_TRUE(scene.setSettings(settings));
    const auto path = folder.getPath() / "scene.json";
    ASSERT_TRUE(panda::scene::io::saveScene(scene, path));

    const auto restored = panda::scene::io::loadScene(engine(), path);
    ASSERT_TRUE(restored) << restored.error().message;
    EXPECT_FLOAT_EQ(restored->getSettings().environmentIntensity, 2.5F);
    EXPECT_FALSE(restored->getSettings().screenSpaceOcclusionEnabled);
}

TEST_F(SceneFileIOSystem, SavesAnImportedObjAndRestoresItsSidecars)
{
    const auto& root = folder.getPath();
    const auto modelDirectory = std::filesystem::path {u8"modele-\u017C\u00F3\u0142w"};
    ASSERT_TRUE(std::filesystem::create_directory(root / modelDirectory));
    for (const auto* file : {"portable-scene.obj", "portable-scene.mtl", "portable-color.png"})
    {
        ASSERT_TRUE(std::filesystem::copy_file(fixtures / file, root / modelDirectory / file));
    }
    const auto model = panda::import::loadModel(engine(), root, modelDirectory / "portable-scene.obj");
    ASSERT_TRUE(model) << model.error().message;
    ASSERT_EQ(model->getTextures().size(), 1U);
    ASSERT_EQ(model->getMeshes().size(), 1U);
    EXPECT_FALSE(model->getMeshes().front().cpuGeometry);
    auto scene = panda::scene::Scene {};
    const auto inserted = model->instantiate(scene);
    ASSERT_TRUE(inserted) << inserted.error().message;
    const auto path = root / "scene.json";
    ASSERT_TRUE(panda::scene::io::saveScene(scene, path));
    const auto restored = panda::scene::io::loadScene(engine(), path);
    ASSERT_TRUE(restored) << restored.error().message;
    const auto materialId = std::ranges::find_if(inserted->materials, [&](const auto& mapping) {
        return mapping.first == model->getMeshes().front().materialSelector;
    });
    ASSERT_NE(materialId, inserted->materials.end());
    const auto material = restored->getMaterial(materialId->second);
    ASSERT_TRUE(material);
    EXPECT_EQ(material->baseColorTexture.getFormat(), panda::resources::PixelFormat::Rgba8Srgb);
    ASSERT_TRUE(std::filesystem::remove(root / modelDirectory / "portable-color.png"));
    EXPECT_FALSE(panda::scene::io::loadScene(engine(), path));
}

TEST_F(SceneFileIOSystem, CoalescesRepeatedImportedAssetSourcesWhenSaved)
{
    const auto& root = folder.getPath();
    for (const auto* file : {"portable-scene.obj", "portable-scene.mtl", "portable-color.png"})
    {
        ASSERT_TRUE(std::filesystem::copy_file(fixtures / file, root / file));
    }

    auto scene = panda::scene::Scene {};
    for (auto index = std::size_t {}; index < 2; ++index)
    {
        const auto model = panda::import::loadModel(engine(), root, "portable-scene.obj");
        ASSERT_TRUE(model) << model.error().message;
        ASSERT_TRUE(model->instantiate(scene));
    }

    const auto path = root / "scene.json";
    ASSERT_TRUE(panda::scene::io::saveScene(scene, path));
    const auto restored = panda::scene::io::loadScene(engine(), path);
    ASSERT_TRUE(restored) << restored.error().message;
}

TEST_F(SceneFileIOSystem, GroupsEntitiesThatUseTheSameImportedMesh)
{
    auto model = panda::import::loadModel(engine(), fixtures, "portable-scene.obj", {.retainCpuMesh = true});
    ASSERT_TRUE(model) << model.error().message;
    ASSERT_EQ(model->getMeshes().size(), 1U);
    ASSERT_TRUE(model->getMeshes().front().cpuGeometry);
    const auto meshes = model->getMeshes();
    const auto& selector = meshes.front().selector;
    auto& repeated = model->root.children.emplace_back();
    repeated.name = "Repeated mesh";
    repeated.meshSelectors.push_back(selector);

    auto scene = panda::scene::Scene {};
    const auto inserted = model->instantiate(scene);
    ASSERT_TRUE(inserted) << inserted.error().message;
    const auto objects = std::ranges::find_if(inserted->objects, [&](const auto& mapping) {
        return mapping.first == selector;
    });
    ASSERT_NE(objects, inserted->objects.end());
    ASSERT_EQ(objects->second.size(), 2U);
    EXPECT_NE(objects->second.front(), objects->second.back());
    EXPECT_TRUE(scene.isAlive(objects->second.front()));
    EXPECT_TRUE(scene.isAlive(objects->second.back()));
}

TEST_F(SceneFileIOSystem, ImportsDistinctGltfSamplersForOneImage)
{
    const auto model = panda::import::loadModel(engine(), fixtures, "sampler-filters.gltf", {.strict = true});
    ASSERT_TRUE(model) << model.error().message;
    ASSERT_EQ(model->getTextures().size(), 2U);
    expectSampler(*model,
                  "texture/0/color",
                  {.minFilter = panda::resources::TextureFilterMode::Nearest,
                   .magFilter = panda::resources::TextureFilterMode::Linear,
                   .mipmapFilter = panda::resources::TextureMipmapFilterMode::Linear,
                   .addressModeU = panda::resources::TextureAddressMode::ClampToEdge,
                   .addressModeV = panda::resources::TextureAddressMode::MirroredRepeat},
                  1U);
    expectSampler(*model,
                  "texture/1/color",
                  {.minFilter = panda::resources::TextureFilterMode::Linear,
                   .magFilter = panda::resources::TextureFilterMode::Nearest,
                   .mipmapFilter = panda::resources::TextureMipmapFilterMode::Nearest,
                   .addressModeU = panda::resources::TextureAddressMode::Repeat,
                   .addressModeV = panda::resources::TextureAddressMode::ClampToEdge},
                  2U);

    const auto camera = panda::rendering::createRenderCamera({
        .position = {0.0F, 0.0F, 3.0F},
        .target = {},
        .up = {0.0F, 1.0F, 0.0F},
        .aspectRatio = 1.0F,
        .lens = panda::rendering::PerspectiveLens {.verticalFieldOfViewRadians = 1.04719755F,
                     .nearPlane = 0.1F,
                     .farPlane = 10.0F}
    });
    ASSERT_TRUE(camera) << camera.error().message;
    auto view = panda::rendering::RenderView {.camera = *camera,
                                              .lights = {},
                                              .meshes = {},
                                              .environment = {},
                                              .skybox = {},
                                              .proceduralDraws = {}};
    view.requestedSampleCount = panda::rendering::SampleCount::One;
    for (const auto& mesh : model->getMeshes())
    {
        const auto* material = model->findMaterial(mesh.materialSelector);
        ASSERT_NE(material, nullptr);
        view.meshes.push_back({.mesh = mesh.mesh, .material = material->material, .shaderResources = {}});
    }
    const auto target = engine().getResourceManager().createOffscreenTarget({
        .extent = {32, 32}
    });
    ASSERT_TRUE(target) << target.error().message;
    const auto firstFrame = engine().getOffscreenRenderer().beginFrame(*target).and_then([&](auto&& frameScope) {
        return frameScope.render(view);
    });
    ASSERT_TRUE(firstFrame) << firstFrame.error().message;
    const auto cachedSamplerFrame =
        engine().getOffscreenRenderer().beginFrame(*target).and_then([&](auto&& frameScope) {
            return frameScope.render(view);
        });
    ASSERT_TRUE(cachedSamplerFrame) << cachedSamplerFrame.error().message;
}

TEST_F(SceneFileIOSystem, StrictImportRejectsMissingTextureThatDefaultImportReports)
{
    const auto& root = folder.getPath();
    ASSERT_TRUE(std::filesystem::copy_file(fixtures / "portable-scene.obj", root / "portable-scene.obj"));
    ASSERT_TRUE(std::filesystem::copy_file(fixtures / "portable-scene.mtl", root / "portable-scene.mtl"));
    const auto imported = panda::import::loadModel(engine(), root, "portable-scene.obj");
    ASSERT_TRUE(imported) << imported.error().message;
    ASSERT_EQ(imported->getWarnings().size(), 1U);
    EXPECT_EQ(imported->getWarnings().front().code, panda::import::ImportWarningCode::TextureUnavailable);
    EXPECT_TRUE(imported->getTextures().empty());

    const auto strict = panda::import::loadModel(engine(), root, "portable-scene.obj", {.strict = true});
    ASSERT_FALSE(strict);
    EXPECT_EQ(strict.error().code, panda::ErrorCode::Unsupported);
}

TEST_F(SceneFileIOSystem, SaveFailurePreservesAnExistingFile)
{
    const auto path = folder.getPath() / "scene.json";
    auto scene = panda::scene::Scene {};
    ASSERT_TRUE(panda::scene::io::saveScene(scene, path));
    const auto mesh = engine().getResourceManager().createMeshForGeometry(panda::geometry::createCubeGeometry());
    ASSERT_TRUE(mesh);
    const auto id = panda::scene::ObjectId {88};
    const auto entity = scene.createEntity(id, {.name = "Runtime mesh"});
    ASSERT_TRUE(entity);
    ASSERT_TRUE(scene.setMesh(*entity, panda::scene::MeshComponent {.mesh = *mesh}));
    const auto saved = panda::scene::io::saveScene(scene, path);
    ASSERT_FALSE(saved);
    EXPECT_EQ(saved.error().code, panda::ErrorCode::NotSerializable);
    const auto restored = panda::scene::io::loadScene(engine(), path);
    ASSERT_TRUE(restored);
    EXPECT_FALSE(restored->findEntity(id));
}
