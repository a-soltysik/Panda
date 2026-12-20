#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstdint>
#include <glm/ext/matrix_float3x3.hpp>
#include <glm/ext/matrix_float4x4.hpp>
#include <glm/matrix.hpp>
#include <limits>
#include <optional>
#include <panda/Engine.hpp>
#include <panda/Error.hpp>
#include <panda/diagnostics/Assert.hpp>
#include <panda/rendering/Camera.hpp>
#include <panda/rendering/FrameResult.hpp>
#include <panda/rendering/GraphicsProgram.hpp>
#include <panda/rendering/OffscreenTarget.hpp>
#include <panda/rendering/RenderView.hpp>
#include <panda/resources/Mesh.hpp>
#include <panda/resources/PixelFormat.hpp>
#include <panda/resources/Texture.hpp>
#include <panda/scene/Entity.hpp>
#include <panda/scene/Scene.hpp>
#include <panda/submission/SubmissionManager.hpp>
#include <panda/tools/debug/Draw.hpp>
#include <test/application_shader/ShaderResources.hpp>
#include <utility>
#include <variant>

#include "EnvironmentLighting.hpp"
#include "LogCapture.hpp"
#include "RenderingTestSupport.hpp"
#include "SceneDocument.hpp"
#include "SceneDocumentAdapter.hpp"
#include "TestGeometry.hpp"

namespace
{
class SceneRenderingSystem : public testing::Test
{
protected:
    static void selectCamera(panda::scene::Scene& scene)
    {
        const auto camera = scene.createEntity({.name = "Camera"});
        ASSERT_TRUE(camera);
        ASSERT_TRUE(scene.setCamera(*camera, panda::rendering::PerspectiveLens {}));
        ASSERT_TRUE(scene.setActiveCamera(*camera));
    }

    void SetUp() override
    {
        auto created = panda::Engine::create({.applicationName = "Panda headless scene", .enableValidation = true});
        if (!created && created.error().code == panda::ErrorCode::Unsupported)
        {
            GTEST_SKIP() << created.error().message;
        }
        ASSERT_TRUE(created) << created.error().message;
        context.emplace(std::move(*created));
        auto target =
            context->getResourceManager().createOffscreenTarget({.extent = panda::test::rendering::renderExtent});
        ASSERT_TRUE(target) << target.error().message;
        renderTarget = std::move(*target);
    }

    void TearDown() override
    {
        renderTarget = {};
        context.reset();
        panda::test::expectNoLogErrors(records);
    }

    auto activeEngine() -> panda::Engine&
    {
        return panda::expect(context, "Scene system test has no initialized Engine");
    }

    std::optional<panda::Engine> context;
    panda::rendering::OffscreenTarget renderTarget;
    panda::test::LogRecords records;
    panda::test::ProcessSinkRegistration capture {records};
};

struct SceneRoundTripFixture
{
    panda::scene::Scene scene;
    panda::scene::Entity orthographicCamera;
    panda::scene::SceneSettings settings;
    panda::resources::Mesh mesh;
    panda::resources::Texture baseColorTexture;
    panda::rendering::EnvironmentLighting environment;
    panda::resources::Texture skybox;
    panda::rendering::GraphicsProgram program;
    panda::rendering::Material material;
    panda::scene::MaterialId materialId {0};
    panda::scene::detail::SceneExport saved;
};

void createSceneRoundTripResources(const panda::Engine& engine, SceneRoundTripFixture& fixture)
{
    auto mesh = engine.getResourceManager().createMeshForGeometry(panda::test::makeTestTriangleGeometry());
    ASSERT_TRUE(mesh);
    fixture.mesh = std::move(*mesh);

    auto texture = engine.getResourceManager().createTexture({
        .extent = {1, 1},
        .format = panda::resources::PixelFormat::Rgba8Unorm,
        .usage = panda::resources::TextureUsage::TransferDestination | panda::resources::TextureUsage::Sampled
    });
    ASSERT_TRUE(texture);
    fixture.baseColorTexture = std::move(*texture);

    auto environment = panda::test::createEnvironmentLightingFixture(engine);
    ASSERT_TRUE(environment);
    fixture.environment = std::move(*environment);
    auto skybox = panda::test::createSkyboxFixture(engine);
    ASSERT_TRUE(skybox);
    fixture.skybox = std::move(*skybox);

    const auto vertex =
        panda::expect(test::application_shader::findShader("fixtures/shaders/application_resources.vert"),
                      "Find test vertex shader");
    const auto fragment =
        panda::expect(test::application_shader::findShader("fixtures/shaders/application_resources.frag"),
                      "Find test fragment shader");
    auto program = engine.getResourceManager().createGraphicsProgram({
        .vertex = {.words = vertex.words,   .label = vertex.key  },
        .fragment = {.words = fragment.words, .label = fragment.key},
        .vertexInput = panda::rendering::ShaderVertexInput::StandardMesh,
        .shadow = panda::rendering::ShaderShadowMode::None
    });
    ASSERT_TRUE(program) << program.error().message;
    fixture.program = std::move(*program);
}

void registerSceneRoundTripMaterial(SceneRoundTripFixture& fixture)
{
    fixture.material.model = panda::rendering::MaterialModel::Unlit;
    fixture.material.baseColor = {0.2F, 0.3F, 0.4F, 0.5F};
    fixture.material.baseColorTexture = fixture.baseColorTexture;
    fixture.material.metallicRoughnessTexture = fixture.baseColorTexture;
    fixture.material.emissiveTexture = fixture.baseColorTexture;
    fixture.material.normalTexture = fixture.baseColorTexture;
    fixture.material.occlusionTexture = fixture.baseColorTexture;
    fixture.material.shaderProgram = fixture.program;
    fixture.material.renderFace = panda::rendering::RenderFace::Both;
    fixture.material.alphaMode = panda::rendering::AlphaMode::Mask;
    fixture.material.alphaCutoff = 0.3F;
    fixture.material.metallic = 0.75F;
    fixture.material.roughness = 0.25F;
    fixture.material.emissive = {0.1F, 0.2F, 0.3F};
    fixture.material.normalScale = 0.8F;
    fixture.material.occlusionStrength = 0.6F;
    const auto materialId = fixture.scene.createMaterial(fixture.material);
    ASSERT_TRUE(materialId);
    fixture.materialId = *materialId;
}

void createSceneRoundTripMeshObject(SceneRoundTripFixture& fixture, const panda::scene::Entity& parent);
void createSceneRoundTripCameras(SceneRoundTripFixture& fixture);
void addSceneRoundTripDirectionalLight(SceneRoundTripFixture& fixture);
void addSceneRoundTripPointLight(SceneRoundTripFixture& fixture);
void addSceneRoundTripSpotLight(SceneRoundTripFixture& fixture);

void createSceneRoundTripObjects(SceneRoundTripFixture& fixture)
{
    createSceneRoundTripCameras(fixture);
    createSceneRoundTripMeshObject(fixture, fixture.orthographicCamera);

    addSceneRoundTripDirectionalLight(fixture);
    addSceneRoundTripPointLight(fixture);
    addSceneRoundTripSpotLight(fixture);
    ASSERT_TRUE(fixture.scene.setEnvironment(fixture.environment));
    ASSERT_TRUE(fixture.scene.setSkybox(fixture.skybox));
}

void createSceneRoundTripCameras(SceneRoundTripFixture& fixture)
{
    const auto camera = fixture.scene.createEntity({.name = "Camera"});
    const auto orthographicCamera = fixture.scene.createEntity({.name = "Orthographic camera"});
    ASSERT_TRUE(camera);
    ASSERT_TRUE(orthographicCamera);
    ASSERT_TRUE(fixture.scene.setCamera(*camera, panda::rendering::PerspectiveLens {}));
    ASSERT_TRUE(fixture.scene.setActiveCamera(*camera));
    ASSERT_TRUE(fixture.scene.setCamera(*orthographicCamera, panda::rendering::OrthographicLens {.height = 12.0F}));
    ASSERT_TRUE(fixture.scene.setVisible(*orthographicCamera, false));
    fixture.orthographicCamera = *orthographicCamera;
}

void createSceneRoundTripMeshObject(SceneRoundTripFixture& fixture, const panda::scene::Entity& parent)
{
    const auto object = fixture.scene.createEntity({.name = "Mesh"});
    ASSERT_TRUE(object);
    ASSERT_TRUE(fixture.scene.setParent(*object, parent));
    ASSERT_TRUE(fixture.scene.setMesh(*object, panda::scene::MeshComponent {.mesh = fixture.mesh}));
    ASSERT_TRUE(fixture.scene.setEntityMaterial(*object, fixture.materialId));
}

void addSceneRoundTripDirectionalLight(SceneRoundTripFixture& fixture)
{
    const auto directionalLight = fixture.scene.createEntity({.name = "Directional light"});
    ASSERT_TRUE(directionalLight);
    ASSERT_TRUE(fixture.scene.setLight(
        *directionalLight,
        panda::rendering::DirectionalLightSettings {.intensity = 2.0F,
                                                    .shadow = panda::rendering::ShadowSettings {},
                                                    .shadowCoverageMeters = 40.0F}));
}

void addSceneRoundTripPointLight(SceneRoundTripFixture& fixture)
{
    const auto pointLight = fixture.scene.createEntity({.name = "Point light"});
    ASSERT_TRUE(pointLight);
    ASSERT_TRUE(fixture.scene.setLight(
        *pointLight,
        panda::rendering::PointLightSettings {.intensity = 1.5F, .rangeMeters = 8.0F, .shadow = std::nullopt}));
    ASSERT_TRUE(fixture.scene.setVisible(*pointLight, false));
}

void addSceneRoundTripSpotLight(SceneRoundTripFixture& fixture)
{
    const auto spotLight = fixture.scene.createEntity({.name = "Spot light"});
    ASSERT_TRUE(spotLight);
    ASSERT_TRUE(fixture.scene.setLight(*spotLight,
                                       panda::rendering::SpotLightSettings {.rangeMeters = 10.0F,
                                                                            .innerConeAngleRadians = 0.2F,
                                                                            .outerConeAngleRadians = 0.4F,
                                                                            .shadow = std::nullopt}));
}

void prepareSceneRoundTrip(SceneRoundTripFixture& fixture, const panda::Engine& engine)
{
    fixture.settings = {
        .ambientColor = {0.2F, 0.3F, 0.4F},
        .ambientIntensity = 0.5F,
        .requestedSampleCount = panda::rendering::SampleCount::Two,
        .backgroundColor = {0.6F, 0.7F, 0.8F}
    };
    ASSERT_TRUE(fixture.scene.setSettings(fixture.settings));
    createSceneRoundTripResources(engine, fixture);
    registerSceneRoundTripMaterial(fixture);
    createSceneRoundTripObjects(fixture);
    auto saved = panda::scene::detail::SceneDocumentAdapter::exportDocument(fixture.scene);
    ASSERT_TRUE(saved) << saved.error().message;
    fixture.saved = std::move(*saved);
}

auto sceneAssetIdFor(const panda::scene::detail::SceneExport& saved, std::uint64_t resourceId)
    -> std::optional<panda::scene::detail::AssetId>
{
    const auto found = std::ranges::find_if(saved.assets, [resourceId](const auto& asset) {
        return std::visit(
                   [](const auto& resource) {
                       return resource.getId();
                   },
                   asset.resource) == resourceId;
    });
    return found == saved.assets.end() ? std::nullopt : std::optional {found->id};
}

auto findSerializedMaterial(const SceneRoundTripFixture& fixture)
{
    return std::ranges::find(fixture.saved.document.materials,
                             fixture.materialId,
                             &panda::scene::detail::SceneMaterialDocument::id);
}

void expectSerializedMaterialTextures(const panda::scene::detail::SceneMaterialDocument& material)
{
    EXPECT_EQ(material.metallicRoughnessTextureAssetId, material.baseColorTextureAssetId);
    EXPECT_EQ(material.emissiveTextureAssetId, material.baseColorTextureAssetId);
    EXPECT_EQ(material.normalTextureAssetId, material.baseColorTextureAssetId);
    EXPECT_EQ(material.occlusionTextureAssetId, material.baseColorTextureAssetId);
}

void expectSerializedMaterialReferences(const SceneRoundTripFixture& fixture)
{
    const auto material = findSerializedMaterial(fixture);
    ASSERT_NE(material, fixture.saved.document.materials.end());
    ASSERT_TRUE(material->baseColorTextureAssetId);
    ASSERT_TRUE(material->shaderProgramAssetId);
    EXPECT_EQ(material->baseColorTextureAssetId, sceneAssetIdFor(fixture.saved, fixture.baseColorTexture.getId()));
    EXPECT_EQ(material->shaderProgramAssetId, sceneAssetIdFor(fixture.saved, fixture.program.getId()));
    expectSerializedMaterialTextures(*material);
}

void expectSerializedMeshObject(const SceneRoundTripFixture& fixture)
{
    const auto object = std::ranges::find_if(fixture.saved.document.objects, [](const auto& entry) {
        return entry.mesh.has_value();
    });
    ASSERT_NE(object, fixture.saved.document.objects.end());
    ASSERT_TRUE(object->mesh->materialId);
    EXPECT_EQ(object->mesh->materialId, fixture.materialId);
    EXPECT_TRUE(object->parentId);
}

void expectSerializedOrthographicCamera(const panda::scene::detail::SceneDocument& document)
{
    const auto camera = std::ranges::find_if(document.objects, [](const auto& entry) {
        return entry.name == "Orthographic camera";
    });
    ASSERT_NE(camera, document.objects.end());
    ASSERT_TRUE(camera->camera);
    EXPECT_TRUE(std::holds_alternative<panda::rendering::OrthographicLens>(*camera->camera));
    EXPECT_FALSE(camera->visible);
}

void expectSerializedLights(const panda::scene::detail::SceneDocument& document)
{
    EXPECT_TRUE(std::ranges::any_of(document.objects, [](const auto& entry) {
        return entry.light && std::holds_alternative<panda::rendering::DirectionalLightSettings>(*entry.light);
    }));
    EXPECT_TRUE(std::ranges::any_of(document.objects, [](const auto& entry) {
        return entry.light && std::holds_alternative<panda::rendering::PointLightSettings>(*entry.light) &&
               !entry.visible;
    }));
    EXPECT_TRUE(std::ranges::any_of(document.objects, [](const auto& entry) {
        return entry.light && std::holds_alternative<panda::rendering::SpotLightSettings>(*entry.light);
    }));
}

void expectSerializedEnvironment(const SceneRoundTripFixture& fixture)
{
    const auto& document = fixture.saved.document;
    const auto diffuse = sceneAssetIdFor(fixture.saved, fixture.environment.diffuseIrradiance.getId());
    const auto specular = sceneAssetIdFor(fixture.saved, fixture.environment.specularRadiance.getId());
    const auto skybox = sceneAssetIdFor(fixture.saved, fixture.skybox.getId());
    EXPECT_EQ(document.environment->diffuseIrradianceAssetId, diffuse);
    EXPECT_EQ(document.environment->specularRadianceAssetId, specular);
    EXPECT_EQ(document.skyboxAssetId, skybox);
}

void expectSerializedScene(const SceneRoundTripFixture& fixture)
{
    EXPECT_EQ(fixture.saved.document.materials.size(), 2U);
    EXPECT_EQ(fixture.saved.document.objects.size(), 6U);
    EXPECT_EQ(fixture.saved.assets.size(), 6U);
    ASSERT_TRUE(fixture.saved.document.environment);
    ASSERT_TRUE(fixture.saved.document.skyboxAssetId);
    expectSerializedMaterialReferences(fixture);
    expectSerializedMeshObject(fixture);
    expectSerializedOrthographicCamera(fixture.saved.document);
    expectSerializedLights(fixture.saved.document);
    expectSerializedEnvironment(fixture);
}

void expectRestoredMaterialAppearance(const panda::rendering::Material& material,
                                      const panda::rendering::Material& expected)
{
    EXPECT_EQ(material.baseColor, expected.baseColor);
    EXPECT_EQ(material.model, expected.model);
    EXPECT_EQ(material.renderFace, expected.renderFace);
    EXPECT_EQ(material.alphaMode, expected.alphaMode);
    EXPECT_EQ(material.alphaCutoff, expected.alphaCutoff);
}

void expectRestoredMaterialSurface(const panda::rendering::Material& material,
                                   const panda::rendering::Material& expected)
{
    EXPECT_EQ(material.metallic, expected.metallic);
    EXPECT_EQ(material.roughness, expected.roughness);
    EXPECT_EQ(material.emissive, expected.emissive);
    EXPECT_EQ(material.normalScale, expected.normalScale);
    EXPECT_EQ(material.occlusionStrength, expected.occlusionStrength);
}

void expectRestoredMaterialTextures(const SceneRoundTripFixture& fixture, const panda::rendering::Material& material)
{
    EXPECT_EQ(material.baseColorTexture.getId(), fixture.baseColorTexture.getId());
    EXPECT_EQ(material.metallicRoughnessTexture.getId(), fixture.baseColorTexture.getId());
    EXPECT_EQ(material.emissiveTexture.getId(), fixture.baseColorTexture.getId());
    EXPECT_EQ(material.normalTexture.getId(), fixture.baseColorTexture.getId());
    EXPECT_EQ(material.occlusionTexture.getId(), fixture.baseColorTexture.getId());
}

void expectRestoredMaterial(const SceneRoundTripFixture& fixture, const panda::scene::Scene& restored)
{
    const auto material = restored.getMaterial(fixture.materialId);
    ASSERT_TRUE(material);
    expectRestoredMaterialAppearance(*material, fixture.material);
    expectRestoredMaterialSurface(*material, fixture.material);
    expectRestoredMaterialTextures(fixture, *material);
    EXPECT_TRUE(material->shaderProgram.isValid());
    EXPECT_EQ(material->shaderProgram.getId(), fixture.program.getId());
}

void expectRestoredSceneSettings(const SceneRoundTripFixture& fixture, const panda::scene::Scene& restored)
{
    EXPECT_EQ(restored.getSettings().ambientColor, fixture.settings.ambientColor);
    EXPECT_EQ(restored.getSettings().ambientIntensity, fixture.settings.ambientIntensity);
    EXPECT_EQ(restored.getSettings().requestedSampleCount, fixture.settings.requestedSampleCount);
    EXPECT_EQ(restored.getSettings().backgroundColor, fixture.settings.backgroundColor);
}

void expectRenderViewSettings(const SceneRoundTripFixture& fixture, const panda::rendering::RenderView& view)
{
    EXPECT_EQ(view.ambientColor, fixture.settings.ambientColor);
    EXPECT_EQ(view.ambientIntensity, fixture.settings.ambientIntensity);
    EXPECT_EQ(view.requestedSampleCount, fixture.settings.requestedSampleCount);
    EXPECT_EQ(view.backgroundColor, fixture.settings.backgroundColor);
}

void expectRenderViewAssets(const SceneRoundTripFixture& fixture, const panda::rendering::RenderView& view)
{
    ASSERT_TRUE(view.environment);
    EXPECT_EQ(view.environment->diffuseIrradiance.getId(), fixture.environment.diffuseIrradiance.getId());
    EXPECT_EQ(view.environment->specularRadiance.getId(), fixture.environment.specularRadiance.getId());
    ASSERT_TRUE(view.skybox);
    EXPECT_EQ(view.skybox->getId(), fixture.skybox.getId());
}

void expectRenderViewMesh(const SceneRoundTripFixture& fixture, const panda::rendering::RenderView& view)
{
    ASSERT_EQ(view.meshes.size(), 1U);
    EXPECT_EQ(view.meshes.front().material.baseColor, fixture.material.baseColor);
    EXPECT_EQ(view.meshes.front().material.renderFace, fixture.material.renderFace);
    EXPECT_EQ(view.meshes.front().material.shaderProgram.getId(), fixture.program.getId());
}

void expectRestoredRenderView(const SceneRoundTripFixture& fixture, panda::scene::Scene& restored)
{
    const auto view = restored.createRenderView(1.0F);
    ASSERT_TRUE(view) << view.error().message;
    expectRenderViewSettings(fixture, *view);
    expectRenderViewAssets(fixture, *view);
    expectRenderViewMesh(fixture, *view);
    EXPECT_EQ(view->lights.size(), 2U);
}

void expectRestoredAssetsRetained(const SceneRoundTripFixture& fixture, const panda::scene::Scene& restored)
{
    const auto exported = panda::scene::detail::SceneDocumentAdapter::exportDocument(restored);
    ASSERT_TRUE(exported) << exported.error().message;
    for (const auto& asset : fixture.saved.assets)
    {
        EXPECT_NE(std::ranges::find(exported->assets, asset.id, &panda::scene::detail::SceneAsset::id),
                  exported->assets.end());
    }
}
}

TEST_F(SceneRenderingSystem, BuildsHeadlessSnapshotAndRetainsDeletedObjectMesh)
{
    auto scene = panda::scene::Scene {};

    selectCamera(scene);
    auto mesh = activeEngine().getResourceManager().createMeshForGeometry(panda::test::makeTestTriangleGeometry());
    ASSERT_TRUE(mesh);
    const auto object = scene.createEntity({.name = {}, .localTransform = {.position = {2.0F, 0.0F, 0.0F}}});
    ASSERT_TRUE(object);
    auto material = panda::rendering::Material {};
    material.metallic = 0.75F;
    material.roughness = 0.25F;
    const auto materialId = scene.createMaterial(material);
    ASSERT_TRUE(materialId);
    ASSERT_TRUE(scene.setMesh(*object, panda::scene::MeshComponent {.mesh = *mesh, .materialId = *materialId}));
    auto moved = std::move(scene);
    EXPECT_TRUE(moved.isAlive(*object));
    const auto view = moved.createRenderView(1.5F);
    ASSERT_TRUE(view) << view.error().message;
    ASSERT_EQ(view->meshes.size(), 1);
    EXPECT_EQ(view->meshes.front().instances.front().modelMatrix[3].x, 2.0F);
    EXPECT_FLOAT_EQ(view->meshes.front().material.metallic, 0.75F);
    EXPECT_FLOAT_EQ(view->meshes.front().material.roughness, 0.25F);
    ASSERT_TRUE(moved.destroyEntity(*object));
    *mesh = panda::resources::Mesh {};
    EXPECT_TRUE(view->meshes.front().mesh.isValid());
    const auto empty = moved.createRenderView(1.5F);
    ASSERT_TRUE(empty);
    EXPECT_TRUE(empty->meshes.empty());
}

TEST_F(SceneRenderingSystem, RestoresSharedMeshAndKeepsItsDocumentId)
{
    auto scene = panda::scene::Scene {};
    const auto mesh =
        activeEngine().getResourceManager().createMeshForGeometry(panda::test::makeTestTriangleGeometry());
    ASSERT_TRUE(mesh);
    EXPECT_NE(mesh->getId(), 0U);
    EXPECT_EQ(panda::resources::Mesh {*mesh}.getId(), mesh->getId());
    auto studio = panda::rendering::Material {};
    studio.roughness = 0.25F;
    ASSERT_TRUE(scene.setMaterial(panda::scene::studioMaterialId, studio));
    for (const auto* name : {"Body", "Wheel"})
    {
        const auto object = scene.createEntity({.name = name});
        ASSERT_TRUE(object);
        ASSERT_TRUE(scene.setMesh(*object, panda::scene::MeshComponent {.mesh = *mesh}));
    }
    const auto saved = panda::scene::detail::SceneDocumentAdapter::exportDocument(scene);
    ASSERT_TRUE(saved) << saved.error().message;
    ASSERT_EQ(saved->assets.size(), 1);
    const auto id = saved->assets.front().id;
    ASSERT_EQ(saved->document.objects.size(), 2);
    for (const auto& object : saved->document.objects)
    {
        ASSERT_TRUE(object.mesh);
        EXPECT_EQ(object.mesh->assetId, id);
    }

    const auto reloadedMesh =
        activeEngine().getResourceManager().createMeshForGeometry(panda::test::makeTestTriangleGeometry());
    ASSERT_TRUE(reloadedMesh);
    ASSERT_NE(*mesh, *reloadedMesh);
    EXPECT_NE(mesh->getId(), reloadedMesh->getId());
    const auto restored =
        panda::scene::detail::SceneDocumentAdapter::fromDocument(saved->document,
                                                                 {
                                                                     {.id = id, .resource = *reloadedMesh}
    });
    ASSERT_TRUE(restored) << restored.error().message;
    const auto exported = panda::scene::detail::SceneDocumentAdapter::exportDocument(*restored);
    ASSERT_TRUE(exported);
    ASSERT_EQ(exported->assets.size(), 1);
    EXPECT_EQ(exported->document.materials.front().roughness, studio.roughness);
    ASSERT_TRUE(exported->document.objects.front().mesh);
    EXPECT_EQ(exported->document.objects.front().mesh->materialId, panda::scene::studioMaterialId);
    EXPECT_EQ(exported->assets.front().id, id);
    EXPECT_EQ(std::get<panda::resources::Mesh>(exported->assets.front().resource), *reloadedMesh);
}

TEST_F(SceneRenderingSystem, RoundTripsSceneSettingsMaterialsAndReferencedAssets)
{
    auto fixture = SceneRoundTripFixture {};
    prepareSceneRoundTrip(fixture, activeEngine());
    expectSerializedScene(fixture);

    auto restored =
        panda::scene::detail::SceneDocumentAdapter::fromDocument(fixture.saved.document, fixture.saved.assets);
    ASSERT_TRUE(restored) << restored.error().message;
    EXPECT_EQ(restored->getDocumentId(), fixture.scene.getDocumentId());
    expectRestoredSceneSettings(fixture, *restored);
    expectRestoredMaterial(fixture, *restored);
    expectRestoredRenderView(fixture, *restored);
    expectRestoredAssetsRetained(fixture, *restored);
}

TEST_F(SceneRenderingSystem, RejectsDuplicateAndMismatchedSceneAssets)
{
    auto& engine = activeEngine();
    auto texture = engine.getResourceManager().createTexture({
        .extent = {1, 1},
        .format = panda::resources::PixelFormat::Rgba8Unorm,
        .usage = panda::resources::TextureUsage::TransferDestination | panda::resources::TextureUsage::Sampled
    });
    ASSERT_TRUE(texture);

    auto document = panda::scene::detail::SceneDocument {};
    document.materials.emplace_back();
    const auto duplicateIdAssets = panda::scene::detail::SceneAssets {
        {.id = panda::scene::detail::AssetId {12}, .resource = *texture},
        {.id = panda::scene::detail::AssetId {12}, .resource = *texture}
    };
    const auto duplicateId = panda::scene::detail::SceneDocumentAdapter::fromDocument(document, duplicateIdAssets);
    ASSERT_FALSE(duplicateId);
    EXPECT_EQ(duplicateId.error().code, panda::ErrorCode::InvalidArgument);

    const auto duplicateResourceAssets = panda::scene::detail::SceneAssets {
        {.id = panda::scene::detail::AssetId {12}, .resource = *texture},
        {.id = panda::scene::detail::AssetId {13}, .resource = *texture}
    };
    const auto duplicateResource =
        panda::scene::detail::SceneDocumentAdapter::fromDocument(document, duplicateResourceAssets);
    ASSERT_FALSE(duplicateResource);
    EXPECT_EQ(duplicateResource.error().code, panda::ErrorCode::InvalidArgument);

    auto meshObject = panda::scene::detail::SceneObjectDocument {};
    meshObject.id = panda::scene::ObjectId {1};
    auto mesh = panda::scene::detail::SceneMeshDocument {};
    mesh.assetId = panda::scene::detail::AssetId {12};
    meshObject.mesh = mesh;
    document.objects.push_back(meshObject);
    const auto wrongTypeAssets = panda::scene::detail::SceneAssets {
        {.id = panda::scene::detail::AssetId {12}, .resource = *texture}
    };
    const auto wrongType = panda::scene::detail::SceneDocumentAdapter::fromDocument(document, wrongTypeAssets);
    ASSERT_FALSE(wrongType);
    EXPECT_EQ(wrongType.error().code, panda::ErrorCode::InvalidArgument);

    const auto uploadOnlyMesh = engine.getResourceManager().createMesh(
        {.vertexCount = 3, .vertexStrideBytes = 16, .indices = std::nullopt, .attributes = {}});
    ASSERT_TRUE(uploadOnlyMesh) << uploadOnlyMesh.error().message;
    const auto incompatibleLayoutAssets = panda::scene::detail::SceneAssets {
        {.id = panda::scene::detail::AssetId {12}, .resource = *uploadOnlyMesh}
    };
    const auto incompatibleLayout =
        panda::scene::detail::SceneDocumentAdapter::fromDocument(document, incompatibleLayoutAssets);
    ASSERT_FALSE(incompatibleLayout);
    EXPECT_EQ(incompatibleLayout.error().code, panda::ErrorCode::InvalidArgument);
}

TEST_F(SceneRenderingSystem, RejectsNewAssetsAfterImportedAssetIdsAreExhausted)
{
    auto& engine = activeEngine();
    const auto importedTexture = engine.getResourceManager().createTexture({
        .extent = {1, 1},
        .format = panda::resources::PixelFormat::Rgba8Unorm,
        .usage = panda::resources::TextureUsage::TransferDestination | panda::resources::TextureUsage::Sampled
    });
    const auto additionalTexture = engine.getResourceManager().createTexture({
        .extent = {1, 1},
        .format = panda::resources::PixelFormat::Rgba8Unorm,
        .usage = panda::resources::TextureUsage::TransferDestination | panda::resources::TextureUsage::Sampled
    });
    ASSERT_TRUE(importedTexture);
    ASSERT_TRUE(additionalTexture);
    const auto vertex =
        panda::expect(test::application_shader::findShader("fixtures/shaders/application_resources.vert"),
                      "Find test vertex shader");
    const auto fragment =
        panda::expect(test::application_shader::findShader("fixtures/shaders/application_resources.frag"),
                      "Find test fragment shader");
    const auto program = engine.getResourceManager().createGraphicsProgram({
        .vertex = {.words = vertex.words,   .label = vertex.key  },
        .fragment = {.words = fragment.words, .label = fragment.key},
        .vertexInput = panda::rendering::ShaderVertexInput::StandardMesh,
        .shadow = panda::rendering::ShaderShadowMode::None
    });
    ASSERT_TRUE(program) << program.error().message;

    auto document = panda::scene::detail::SceneDocument {};
    document.materials.emplace_back();
    const auto exhaustedAssets = panda::scene::detail::SceneAssets {
        {.id = panda::scene::detail::AssetId {std::numeric_limits<std::uint64_t>::max()},
         .resource = *importedTexture}
    };
    auto texturedScene = panda::scene::detail::SceneDocumentAdapter::fromDocument(document, exhaustedAssets);
    ASSERT_TRUE(texturedScene) << texturedScene.error().message;
    auto texturedMaterial = panda::rendering::Material {};
    texturedMaterial.baseColorTexture = *additionalTexture;
    ASSERT_TRUE(texturedScene->createMaterial(std::move(texturedMaterial)));
    const auto textureExport = panda::scene::detail::SceneDocumentAdapter::exportDocument(*texturedScene);
    ASSERT_FALSE(textureExport);
    EXPECT_EQ(textureExport.error().code, panda::ErrorCode::NotSerializable);

    auto shaderScene = panda::scene::detail::SceneDocumentAdapter::fromDocument(document, exhaustedAssets);
    ASSERT_TRUE(shaderScene) << shaderScene.error().message;
    auto shaderMaterial = panda::rendering::Material {};
    shaderMaterial.shaderProgram = *program;
    ASSERT_TRUE(shaderScene->createMaterial(std::move(shaderMaterial)));
    const auto shaderExport = panda::scene::detail::SceneDocumentAdapter::exportDocument(*shaderScene);
    ASSERT_FALSE(shaderExport);
    EXPECT_EQ(shaderExport.error().code, panda::ErrorCode::NotSerializable);
}

TEST_F(SceneRenderingSystem, RejectsUnknownMaterialAndPreservesMeshAssignmentInSnapshot)
{
    auto scene = panda::scene::Scene {};
    auto mesh = activeEngine().getResourceManager().createMeshForGeometry(panda::test::makeTestTriangleGeometry());
    ASSERT_TRUE(mesh);
    const auto parent = scene.createEntity();
    const auto object = scene.createEntity();
    ASSERT_TRUE(parent);
    ASSERT_TRUE(object);
    ASSERT_TRUE(scene.setParent(*object, *parent));
    ASSERT_TRUE(scene.setVisible(*object, false));
    auto material = panda::rendering::Material {};
    material.roughness = 0.25F;
    const auto materialId = scene.createMaterial(material);
    ASSERT_TRUE(materialId);
    ASSERT_TRUE(scene.setMesh(*object, panda::scene::MeshComponent {.mesh = *mesh, .materialId = *materialId}));

    const auto result =
        scene.setMesh(*object,
                      panda::scene::MeshComponent {.mesh = *mesh, .materialId = panda::scene::MaterialId {99}});
    ASSERT_FALSE(result);
    EXPECT_EQ(result.error().code, panda::ErrorCode::InvalidArgument);

    const auto snapshot = scene.getSnapshot();
    ASSERT_EQ(snapshot.objects.size(), 2U);
    const auto& child = snapshot.objects.back();
    EXPECT_EQ(child.parentId, snapshot.objects.front().id);
    EXPECT_FALSE(child.visible);
    ASSERT_TRUE(child.mesh);
    EXPECT_EQ(child.mesh->materialId, *materialId);
    ASSERT_EQ(snapshot.materials.size(), 2U);
    EXPECT_EQ(snapshot.materials.back().id, *materialId);
    EXPECT_FLOAT_EQ(snapshot.materials.back().material.roughness, 0.25F);
}

TEST_F(SceneRenderingSystem, RestoresOriginalDefaultMaterialFromLegacyDocument)
{
    auto document = panda::scene::detail::SceneDocument {};
    document.materials.emplace_back().roughness = 0.25F;
    auto mesh = activeEngine().getResourceManager().createMeshForGeometry(panda::test::makeTestTriangleGeometry());
    ASSERT_TRUE(mesh);
    const auto assetId = panda::scene::detail::AssetId {1};
    auto& object = document.objects.emplace_back();
    object.id = panda::scene::ObjectId {1};
    object.mesh = panda::scene::detail::SceneMeshDocument {.assetId = assetId, .materialId = std::nullopt};

    auto scene = panda::scene::detail::SceneDocumentAdapter::fromDocument(document,
                                                                          {
                                                                              {.id = assetId, .resource = *mesh}
    });
    ASSERT_TRUE(scene) << scene.error().message;
    const auto snapshot = scene->getSnapshot();
    ASSERT_EQ(snapshot.objects.size(), 1U);
    ASSERT_TRUE(snapshot.objects.front().mesh);
    ASSERT_EQ(snapshot.materials.size(), 2U);
    EXPECT_FLOAT_EQ(snapshot.materials.front().material.roughness, 0.25F);
    EXPECT_EQ(snapshot.objects.front().mesh->materialId, snapshot.materials.back().id);
    EXPECT_FLOAT_EQ(snapshot.materials.back().material.roughness, panda::rendering::Material {}.roughness);
}

TEST_F(SceneRenderingSystem, BatchesCompatibleOpaqueObjectsAndKeepsBlendOrdering)
{
    auto scene = panda::scene::Scene {};
    selectCamera(scene);
    const auto mesh =
        activeEngine().getResourceManager().createMeshForGeometry(panda::test::makeTestTriangleGeometry());
    ASSERT_TRUE(mesh);

    const auto first = scene.createEntity({.name = {}, .localTransform = {.position = {-1.0F, 0.0F, 0.0F}}});
    const auto second = scene.createEntity({.name = {}, .localTransform = {.position = {1.0F, 0.0F, 0.0F}}});
    const auto differentMaterial = scene.createEntity({});
    const auto mirrored = scene.createEntity({.name = {}, .localTransform = {.scale = {-1.0F, 1.0F, 1.0F}}});
    const auto firstBlend = scene.createEntity({.name = {}, .localTransform = {.position = {-0.5F, 0.0F, 0.0F}}});
    const auto secondBlend = scene.createEntity({.name = {}, .localTransform = {.position = {0.5F, 0.0F, 0.0F}}});
    ASSERT_TRUE(first);
    ASSERT_TRUE(second);
    ASSERT_TRUE(differentMaterial);
    ASSERT_TRUE(mirrored);
    ASSERT_TRUE(firstBlend);
    ASSERT_TRUE(secondBlend);

    ASSERT_TRUE(scene.setMesh(*first,
                              panda::scene::MeshComponent {
                                  .mesh = *mesh,
                                  .tint = {1.0F, 0.0F, 0.0F, 1.0F}
    }));
    ASSERT_TRUE(scene.setMesh(*second,
                              panda::scene::MeshComponent {
                                  .mesh = *mesh,
                                  .tint = {0.0F, 1.0F, 0.0F, 1.0F}
    }));
    auto changedMaterial = panda::rendering::Material {};
    changedMaterial.baseColor = {0.5F, 0.5F, 0.5F, 1.0F};
    const auto changedMaterialId = scene.createMaterial(changedMaterial);
    ASSERT_TRUE(changedMaterialId);
    ASSERT_TRUE(scene.setMesh(*differentMaterial,
                              panda::scene::MeshComponent {.mesh = *mesh, .materialId = *changedMaterialId}));
    ASSERT_TRUE(scene.setMesh(*mirrored, panda::scene::MeshComponent {.mesh = *mesh}));
    auto blended = panda::rendering::Material {};
    blended.alphaMode = panda::rendering::AlphaMode::Blend;
    const auto blendedId = scene.createMaterial(blended);
    ASSERT_TRUE(blendedId);
    ASSERT_TRUE(scene.setMesh(*firstBlend, panda::scene::MeshComponent {.mesh = *mesh, .materialId = *blendedId}));
    ASSERT_TRUE(scene.setMesh(*secondBlend, panda::scene::MeshComponent {.mesh = *mesh, .materialId = *blendedId}));

    const auto view = scene.createRenderView(1.0F);

    ASSERT_TRUE(view) << view.error().message;
    ASSERT_EQ(view->meshes.size(), 5U);
    ASSERT_EQ(view->meshes.at(0).instances.size(), 2U);
    EXPECT_FLOAT_EQ(view->meshes.at(0).instances.at(0).modelMatrix[3].x, -1.0F);
    EXPECT_FLOAT_EQ(view->meshes.at(0).instances.at(1).modelMatrix[3].x, 1.0F);
    EXPECT_EQ(view->meshes.at(0).instances.at(0).tint, (glm::vec4 {1.0F, 0.0F, 0.0F, 1.0F}));
    EXPECT_EQ(view->meshes.at(0).instances.at(1).tint, (glm::vec4 {0.0F, 1.0F, 0.0F, 1.0F}));
    EXPECT_EQ(view->meshes.at(1).material.baseColor, (glm::vec4 {0.5F, 0.5F, 0.5F, 1.0F}));
    EXPECT_EQ(view->meshes.at(2).instances.size(), 1U);
    EXPECT_LT(glm::determinant(glm::mat3 {view->meshes.at(2).instances.front().modelMatrix}), 0.0F);
    EXPECT_EQ(view->meshes.at(3).material.alphaMode, panda::rendering::AlphaMode::Blend);
    EXPECT_EQ(view->meshes.at(4).material.alphaMode, panda::rendering::AlphaMode::Blend);
    EXPECT_EQ(view->meshes.at(3).instances.size(), 1U);
    EXPECT_EQ(view->meshes.at(4).instances.size(), 1U);
}

TEST_F(SceneRenderingSystem, StartsEmptyAndRendersExplicitlyCreatedCameraAndLight)
{
    auto scene = panda::scene::Scene {};

    EXPECT_FALSE(scene.createRenderView(16.0F / 9.0F));

    const auto camera = scene.createEntity({.name = "Camera"});
    ASSERT_TRUE(camera);
    ASSERT_TRUE(scene.setCamera(*camera, panda::rendering::PerspectiveLens {}));
    ASSERT_TRUE(scene.setActiveCamera(*camera));
    const auto unlitView = scene.createRenderView(16.0F / 9.0F);
    ASSERT_TRUE(unlitView);
    EXPECT_EQ(unlitView->camera.position, glm::vec3 {});
    EXPECT_TRUE(unlitView->lights.empty());

    ASSERT_TRUE(scene.setLocalTransform(*camera,
                                        {
                                            .position = {1.0F, 2.0F, 3.0F}
    }));
    const auto editedView = scene.createRenderView(16.0F / 9.0F);
    ASSERT_TRUE(editedView);
    EXPECT_EQ(editedView->camera.position, (glm::vec3 {1.0F, 2.0F, 3.0F}));

    const auto light = scene.createEntity({.name = "Sun"});
    ASSERT_TRUE(light);
    ASSERT_TRUE(scene.setLight(*light, panda::rendering::DirectionalLightSettings {}));
    const auto litView = scene.createRenderView(16.0F / 9.0F);
    ASSERT_TRUE(litView);
    ASSERT_EQ(litView->lights.size(), 1U);
    EXPECT_FLOAT_EQ(std::get<panda::rendering::DirectionalLight>(litView->lights.front()).settings.intensity, 3.0F);
    ASSERT_TRUE(scene.setLight(*light, panda::rendering::DirectionalLightSettings {.intensity = 1.5F, .shadow = {}}));
    const auto editedLightView = scene.createRenderView(16.0F / 9.0F);
    ASSERT_TRUE(editedLightView);
    ASSERT_EQ(editedLightView->lights.size(), 1U);
    EXPECT_FLOAT_EQ(std::get<panda::rendering::DirectionalLight>(editedLightView->lights.front()).settings.intensity,
                    1.5F);
}

TEST_F(SceneRenderingSystem, ClonesAndAssignsMaterialsAtomically)
{
    auto mesh = activeEngine().getResourceManager().createMeshForGeometry(panda::test::makeTestTriangleGeometry());
    ASSERT_TRUE(mesh);
    auto scene = panda::scene::Scene {};
    auto material = panda::rendering::Material {};
    material.roughness = 0.25F;
    const auto sharedMaterial = scene.createMaterial(material);
    ASSERT_TRUE(sharedMaterial);
    const auto first = scene.createEntity();
    const auto second = scene.createEntity();
    ASSERT_TRUE(first);
    ASSERT_TRUE(second);
    ASSERT_TRUE(scene.setMesh(*first, panda::scene::MeshComponent {.mesh = *mesh, .materialId = *sharedMaterial}));
    ASSERT_TRUE(scene.setMesh(*second, panda::scene::MeshComponent {.mesh = *mesh, .materialId = *sharedMaterial}));
    const auto clone = scene.cloneAndAssignMaterial(*first);
    ASSERT_TRUE(clone);
    EXPECT_NE(*clone, *sharedMaterial);
    const auto snapshot = scene.getSnapshot();
    EXPECT_EQ(snapshot.objects.at(0).mesh->materialId, *clone);
    EXPECT_EQ(snapshot.objects.at(1).mesh->materialId, *sharedMaterial);
    EXPECT_FLOAT_EQ(scene.getMaterial(*clone)->roughness, material.roughness);
    EXPECT_FALSE(scene.cloneAndAssignMaterial(panda::scene::Entity {}));
    const auto objectWithoutMesh = scene.createEntity();
    ASSERT_TRUE(objectWithoutMesh);
    const auto materialsBeforeFailure = scene.getSnapshot().materials.size();
    EXPECT_FALSE(scene.cloneAndAssignMaterial(*objectWithoutMesh));
    EXPECT_EQ(scene.getSnapshot().materials.size(), materialsBeforeFailure);
}

TEST_F(SceneRenderingSystem, RejectsInvalidLineThicknessForLineBasedDebugShapes)
{
    auto view = panda::rendering::RenderView {};
    view.camera.viewProjection = glm::mat4 {1.0F};
    const auto style = panda::tools::debug::LineStyle {.thicknessMeters = 0.0F};
    auto line = panda::tools::debug::Draw {};
    auto vector = panda::tools::debug::Draw {};
    auto sphere = panda::tools::debug::Draw {};
    line.line({}, {1.0F, 0.0F, 0.0F}, style);
    vector.arrow({}, {1.0F, 0.0F, 0.0F}, style);
    sphere.wireSphere({}, 1.0F, style);
    const auto drawings = std::array {&line, &vector, &sphere};
    for (const auto* drawing : drawings)
    {
        const auto appended = drawing->appendTo(activeEngine(), view);
        ASSERT_FALSE(appended);
        EXPECT_EQ(appended.error().code, panda::ErrorCode::InvalidArgument);
        EXPECT_TRUE(view.meshes.empty());
    }
}

TEST_F(SceneRenderingSystem, RendersAllSpatialDebugShapesWithTheirDepthModes)
{
    auto view = panda::rendering::RenderView {};
    view.camera.viewProjection = glm::mat4 {1.0F};
    auto draw = panda::tools::debug::Draw {};
    const auto visible = panda::tools::debug::LineStyle {
        .color = {1.0F, 0.2F, 0.1F, 1.0F},
        .thicknessMeters = 0.02F
    };
    const auto overlay = panda::tools::debug::LineStyle {
        .color = {0.1F, 0.8F, 1.0F, 1.0F},
        .thicknessMeters = 0.01F,
        .depthTest = false
    };
    draw.line({-0.8F, 0.0F, 0.5F}, {0.8F, 0.0F, 0.5F}, visible);
    draw.line({-0.8F, 0.6F, 0.5F}, {0.8F, 0.6F, 0.5F}, overlay);
    draw.line({0.0F, -0.5F, 0.0F}, {0.0F, 0.5F, 0.0F}, visible);
    draw.line({}, {}, visible);
    draw.arrow({-0.5F, -0.5F, 0.5F}, {0.4F, 0.2F, 0.0F}, visible);
    draw.arrow({}, {1.0F, 0.0F, 0.0F}, visible);
    draw.point({0.0F, 0.0F, 0.5F}, {.sizeMeters = 0.1F});
    draw.wireSphere({0.4F, 0.3F, 0.5F}, 0.15F, visible);
    draw.label({-0.5F, 0.6F, 0.5F}, "Debug", {.depthTest = false});
    draw.label({}, "", {.depthTest = false});

    const auto appended = draw.appendTo(activeEngine(), view);

    ASSERT_TRUE(appended) << appended.error().message;
    ASSERT_EQ(view.meshes.size(), 2U);
    EXPECT_TRUE(view.meshes[0].depthTest);
    EXPECT_FALSE(view.meshes[1].depthTest);
    const auto rendered = activeEngine().getOffscreenRenderer().beginFrame(renderTarget).and_then([&](auto&& frame) {
        return frame.render(view);
    });
    ASSERT_TRUE(rendered) << rendered.error().message;
    ASSERT_TRUE(rendered->presentation);
    EXPECT_EQ(*rendered->presentation, panda::rendering::PresentationStatus::NotApplicable);

    auto emptyGeometry = panda::tools::debug::Draw {};
    emptyGeometry.arrow({}, {});
    auto emptyView = panda::rendering::RenderView {};
    emptyView.camera.viewProjection = glm::mat4 {1.0F};
    ASSERT_TRUE(emptyGeometry.appendTo(activeEngine(), emptyView));
    EXPECT_TRUE(emptyView.meshes.empty());
}

TEST_F(SceneRenderingSystem, RejectsInvalidSpatialDebugLabelsAndCameraMatrices)
{
    auto nonAsciiLabel = panda::tools::debug::Draw {};
    const auto invalidText = std::string {1U, static_cast<char>(0xff)};
    nonAsciiLabel.line({}, {1.0F, 0.0F, 0.0F});
    nonAsciiLabel.label({}, invalidText);
    auto view = panda::rendering::RenderView {};
    view.camera.viewProjection = glm::mat4 {1.0F};
    view.meshes.push_back({});
    const auto invalidLabel = nonAsciiLabel.appendTo(activeEngine(), view);
    ASSERT_FALSE(invalidLabel);
    EXPECT_EQ(invalidLabel.error().code, panda::ErrorCode::InvalidArgument);
    EXPECT_EQ(view.meshes.size(), 1U);

    auto draw = panda::tools::debug::Draw {};
    draw.line({}, {1.0F, 0.0F, 0.0F});
    auto singularView = panda::rendering::RenderView {};
    singularView.camera.viewProjection = glm::mat4 {0.0F};
    singularView.meshes.push_back({});
    const auto singularCamera = draw.appendTo(activeEngine(), singularView);
    ASSERT_FALSE(singularCamera);
    EXPECT_EQ(singularCamera.error().code, panda::ErrorCode::InvalidArgument);
    EXPECT_EQ(singularView.meshes.size(), 1U);
}

TEST(ScenePublicApi, ExercisesObjectIdentityAndOrthographicCameraApi)
{
    auto created = panda::Engine::create({.applicationName = "Panda scene API", .enableValidation = false});
    if (!created && created.error().code == panda::ErrorCode::Unsupported)
    {
        GTEST_SKIP() << created.error().message;
    }
    ASSERT_TRUE(created) << created.error().message;
    auto scene = panda::scene::Scene {};

    const auto objectId = panda::scene::ObjectId {0xfedcba9876543210ULL};
    const auto object = scene.createEntity(objectId, {.name = "stable"});
    ASSERT_TRUE(object);
    const auto resolvedId = scene.getObjectId(*object);
    ASSERT_TRUE(resolvedId);
    EXPECT_EQ(*resolvedId, objectId);
    const auto foundEntity = scene.findEntity(objectId);
    ASSERT_TRUE(foundEntity.has_value()) << "The explicit ObjectId should resolve while its entity is alive";
    EXPECT_EQ(foundEntity.value(), *object);
    EXPECT_FALSE(scene.findEntity(panda::scene::ObjectId {0}));
    ASSERT_TRUE(scene.destroyEntity(*object));
    EXPECT_FALSE(scene.findEntity(objectId));

    const auto camera = scene.createEntity({.name = "Orthographic camera"});
    ASSERT_TRUE(camera);
    ASSERT_TRUE(scene.setCamera(*camera, panda::rendering::OrthographicLens {}));
    ASSERT_TRUE(scene.setActiveCamera(*camera));
    ASSERT_TRUE(scene.createRenderView(1.0F));

    const auto child = scene.createEntity({.name = "Mesh and light"});
    ASSERT_TRUE(child);
    auto mesh = created->getResourceManager().createMeshForGeometry(panda::test::makeTestTriangleGeometry());
    ASSERT_TRUE(mesh);
    ASSERT_TRUE(scene.setParent(*child, *camera));
    ASSERT_TRUE(scene.setMesh(*child, panda::scene::MeshComponent {.mesh = *mesh}));
    ASSERT_TRUE(scene.setLight(*child, panda::rendering::DirectionalLightSettings {}));
    ASSERT_TRUE(scene.destroySubtree(*camera));

    const auto survivor = scene.createEntity();
    ASSERT_TRUE(survivor);
    auto moved = std::move(scene);
    EXPECT_TRUE(moved.isAlive(*survivor));
}

TEST_F(SceneRenderingSystem, RejectsMeshesFromAnotherEngineBeforeSubmission)
{
    auto other = panda::Engine::create();
    ASSERT_TRUE(other);
    auto mesh = other->getResourceManager().createMeshForGeometry(panda::test::makeTestTriangleGeometry());
    ASSERT_TRUE(mesh);
    auto scene = panda::scene::Scene {};

    selectCamera(scene);
    const auto object = scene.createEntity();
    ASSERT_TRUE(object);
    ASSERT_TRUE(scene.setMesh(*object, panda::scene::MeshComponent {.mesh = *mesh}));
    const auto view = scene.createRenderView(1.0F);
    ASSERT_TRUE(view);
    ASSERT_TRUE(renderTarget.isValid());
    const auto rendered =
        activeEngine().getOffscreenRenderer().beginFrame(renderTarget).and_then([&](auto&& frameScope) {
            return frameScope.render(*view);
        });
    ASSERT_FALSE(rendered);
    EXPECT_EQ(rendered.error().code, panda::ErrorCode::InvalidArgument);
    ASSERT_TRUE(scene.setVisible(*object, false));
    EXPECT_TRUE(scene.createRenderView(1.0F));
}

TEST_F(SceneRenderingSystem, RejectsTexturesFromAnotherEngineBeforeSubmission)
{
    auto other = panda::Engine::create();
    ASSERT_TRUE(other);
    auto texture = other->getResourceManager().createTexture({
        .extent = glm::uvec2 {1, 1},
        .format = ::panda::resources::PixelFormat::Rgba8Srgb,
        .usage = ::panda::resources::TextureUsage::TransferDestination | ::panda::resources::TextureUsage::Sampled
    });
    ASSERT_TRUE(texture);

    auto scene = panda::scene::Scene {};

    selectCamera(scene);
    const auto object = scene.createEntity();
    ASSERT_TRUE(object);
    auto mesh = activeEngine().getResourceManager().createMeshForGeometry(panda::test::makeTestTriangleGeometry());
    ASSERT_TRUE(mesh);
    ASSERT_TRUE(scene.setMesh(*object, panda::scene::MeshComponent {.mesh = *mesh}));
    auto view = scene.createRenderView(1.0F);
    ASSERT_TRUE(view);
    view->meshes.front().material.baseColorTexture = *texture;

    ASSERT_TRUE(renderTarget.isValid());
    const auto rendered =
        activeEngine().getOffscreenRenderer().beginFrame(renderTarget).and_then([&](auto&& frameScope) {
            return frameScope.render(*view);
        });
    ASSERT_FALSE(rendered);
    EXPECT_EQ(rendered.error().code, panda::ErrorCode::InvalidArgument);
}

TEST_F(SceneRenderingSystem, MovingScenePreservesIdentity)
{
    auto scene = panda::scene::Scene {};

    const auto entity = scene.createEntity();
    ASSERT_TRUE(entity);
    const auto entityId = scene.getObjectId(*entity);
    ASSERT_TRUE(entityId);
    EXPECT_EQ(scene.findEntity(*entityId), entity);
    ASSERT_TRUE(scene.setName(*entity, "root"));
    const auto name = scene.getName(*entity);
    ASSERT_TRUE(name);
    EXPECT_EQ(*name, "root");
    ASSERT_TRUE(scene.setLocalTransform(*entity,
                                        {
                                            .position = {1.0F, 2.0F, 3.0F}
    }));
    ASSERT_TRUE(scene.getLocalTransform(*entity));
    ASSERT_TRUE(scene.setWorldTransform(*entity,
                                        {
                                            .position = {1.0F, 2.0F, 3.0F}
    }));
    ASSERT_TRUE(scene.getWorldMatrix(*entity));
    const auto parent = scene.getParent(*entity);
    ASSERT_TRUE(parent);
    EXPECT_FALSE(*parent);
    ASSERT_TRUE(scene.setParent(*entity, std::nullopt));
    const auto child = scene.createEntity();
    ASSERT_TRUE(child);
    ASSERT_TRUE(scene.setParent(*child, std::optional<panda::scene::Entity> {*entity}));
    const auto childParent = scene.getParent(*child);
    ASSERT_TRUE(childParent);
    ASSERT_TRUE(childParent->has_value());
    EXPECT_EQ(childParent->value_or(panda::scene::Entity {}), *entity);
    ASSERT_TRUE(scene.destroySubtree(*child));
    ASSERT_TRUE(scene.setMesh(*entity, std::nullopt));
    ASSERT_TRUE(scene.setCamera(*entity, panda::rendering::PerspectiveLens {}));
    ASSERT_TRUE(scene.setActiveCamera(*entity));
    ASSERT_TRUE(scene.setLight(*entity, std::nullopt));
    ASSERT_TRUE(scene.setVisible(*entity, true));
    ASSERT_TRUE(scene.createRenderView(1.0F));
    EXPECT_EQ(*entity, *entity);
    EXPECT_EQ(panda::scene::Entity {}, panda::scene::Entity {});

    auto otherScene = panda::scene::Scene {};

    const auto otherEntity = otherScene.createEntity();
    ASSERT_TRUE(otherEntity);
    EXPECT_NE(*entity, *otherEntity);
    ASSERT_TRUE(otherScene.destroySubtree(*otherEntity));

    auto moved = std::move(scene);

    auto destination = panda::scene::Scene {};

    destination = std::move(moved);
    EXPECT_TRUE(destination.isAlive(*entity));
    auto& target = destination;
    auto& source = target;
    target = std::move(source);
    EXPECT_TRUE(destination.isAlive(*entity));
}
