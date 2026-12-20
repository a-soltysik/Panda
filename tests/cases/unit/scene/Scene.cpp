#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <limits>
#include <optional>
#include <panda/Error.hpp>
#include <panda/rendering/Camera.hpp>
#include <panda/rendering/RenderView.hpp>
#include <panda/rendering/ShaderResources.hpp>
#include <panda/resources/Texture.hpp>
#include <panda/scene/Scene.hpp>
#include <tuple>
#include <utility>
#include <vector>

#include "SceneDocument.hpp"
#include "SceneDocumentAdapter.hpp"

namespace
{
auto validSceneDocument() -> panda::scene::detail::SceneDocument
{
    auto document = panda::scene::detail::SceneDocument {};
    document.documentId = panda::scene::DocumentId {123};
    document.materials.emplace_back();
    auto object = panda::scene::detail::SceneObjectDocument {};
    object.id = panda::scene::ObjectId {1};
    document.objects.push_back(object);
    return document;
}

void expectInvalidDocument(const panda::scene::detail::SceneDocument& document)
{
    const auto restored = panda::scene::detail::SceneDocumentAdapter::fromDocument(document);
    ASSERT_FALSE(restored);
    EXPECT_EQ(restored.error().code, panda::ErrorCode::InvalidArgument);
}
}

TEST(Scene, ConstructsAndPreparesRenderView)
{
    auto scene = std::optional<panda::scene::Scene> {std::in_place};

    const auto missingCamera = scene->createRenderView(1.0F);
    ASSERT_FALSE(missingCamera);
    EXPECT_EQ(missingCamera.error().code, panda::ErrorCode::InvalidArgument);

    const auto camera = scene->createEntity({.name = "Camera"});
    ASSERT_TRUE(camera);
    ASSERT_TRUE(scene->setCamera(*camera, panda::rendering::PerspectiveLens {}));
    ASSERT_TRUE(scene->setActiveCamera(*camera));
    EXPECT_FALSE(scene->createRenderView(0.0F));

    const auto view = scene->createRenderView(1.0F);
    ASSERT_TRUE(view);
    EXPECT_TRUE(view->meshes.empty());
    EXPECT_TRUE(view->lights.empty());
    EXPECT_FALSE(view->environment);
    EXPECT_FALSE(view->skybox);

    ASSERT_TRUE(scene->setActiveCamera(std::nullopt));
    EXPECT_FALSE(scene->createRenderView(1.0F));
    ASSERT_TRUE(scene->setActiveCamera(*camera));

    auto moved = std::move(*scene);
    EXPECT_DEATH(std::ignore = scene->createEntity(), "Cannot use a moved-from Scene");
    EXPECT_DEATH(std::ignore = scene->createRenderView(1.0F), "Cannot use a moved-from Scene");
    EXPECT_FALSE(scene->isValid());
    EXPECT_TRUE(moved.isAlive(*camera));
    EXPECT_TRUE(moved.createRenderView(1.0F));
}

TEST(Scene, CopiesOneObjectSnapshot)
{
    auto scene = panda::scene::Scene {};
    const auto entity = scene.createEntity({.name = "Object", .localTransform = {.position = {1.0F, 2.0F, 3.0F}}});
    ASSERT_TRUE(entity);

    const auto snapshot = scene.getObjectSnapshot(*entity);

    ASSERT_TRUE(snapshot);
    EXPECT_EQ(snapshot->name, "Object");
    EXPECT_EQ(snapshot->localTransform.position, (glm::vec3 {1.0F, 2.0F, 3.0F}));
    EXPECT_FALSE(snapshot->parentId);
    EXPECT_FALSE(snapshot->mesh);
    EXPECT_FALSE(snapshot->camera);
    EXPECT_FALSE(snapshot->light);
    ASSERT_TRUE(scene.destroyEntity(*entity));
    EXPECT_FALSE(scene.getObjectSnapshot(*entity));
}

TEST(Scene, ConvertsToAndFromAHandleFreeDocument)
{
    auto original = panda::scene::Scene {};
    auto camera = original.createEntity({.name = "Camera", .localTransform = {.position = {0.0F, 1.0F, 2.0F}}});
    ASSERT_TRUE(camera);
    ASSERT_TRUE(original.setCamera(*camera, panda::rendering::PerspectiveLens {}));
    ASSERT_TRUE(original.setActiveCamera(*camera));
    auto object = original.createEntity({.name = "Object"});
    ASSERT_TRUE(object);
    ASSERT_TRUE(original.setParent(*object, *camera));

    auto document = panda::scene::detail::SceneDocumentAdapter::toDocument(original);
    ASSERT_TRUE(document) << document.error().message;
    EXPECT_EQ(document->documentId, original.getDocumentId());
    ASSERT_EQ(document->objects.size(), 2);

    auto reconstructed = panda::scene::detail::SceneDocumentAdapter::fromDocument(*document);
    ASSERT_TRUE(reconstructed) << reconstructed.error().message;
    EXPECT_EQ(reconstructed->getDocumentId(), original.getDocumentId());
    const auto cameraId = original.getObjectId(*camera);
    const auto objectId = original.getObjectId(*object);
    ASSERT_TRUE(cameraId);
    ASSERT_TRUE(objectId);
    EXPECT_TRUE(reconstructed->findEntity(*cameraId));
    EXPECT_TRUE(reconstructed->findEntity(*objectId));
    const auto savedAgain = panda::scene::detail::SceneDocumentAdapter::toDocument(*reconstructed);
    ASSERT_TRUE(savedAgain) << savedAgain.error().message;
    EXPECT_EQ(savedAgain->objects.size(), document->objects.size());
}

TEST(Scene, RejectsInvalidHierarchyAndUnresolvedMeshAssets)
{
    auto document = panda::scene::detail::SceneDocument {};
    document.materials.emplace_back();
    auto parent = panda::scene::detail::SceneObjectDocument {};
    parent.id = panda::scene::ObjectId {1};
    parent.parentId = panda::scene::ObjectId {2};
    auto child = panda::scene::detail::SceneObjectDocument {};
    child.id = *parent.parentId;
    child.parentId = parent.id;
    document.objects = {parent, child};
    const auto cycle = panda::scene::detail::SceneDocumentAdapter::fromDocument(document);
    ASSERT_FALSE(cycle);
    EXPECT_EQ(cycle.error().code, panda::ErrorCode::InvalidArgument);

    document.objects.clear();
    auto meshObject = panda::scene::detail::SceneObjectDocument {};
    meshObject.id = panda::scene::ObjectId {3};
    auto mesh = panda::scene::detail::SceneMeshDocument {};
    mesh.assetId = panda::scene::detail::AssetId {17};
    mesh.materialId = panda::scene::MaterialId {0};
    meshObject.mesh = mesh;
    document.objects.push_back(meshObject);
    const auto missingMesh = panda::scene::detail::SceneDocumentAdapter::fromDocument(document);
    ASSERT_FALSE(missingMesh);
    EXPECT_EQ(missingMesh.error().code, panda::ErrorCode::InvalidArgument);
}

TEST(Scene, RejectsInvalidEnvironmentAndSkyboxWithoutChangingSceneState)
{
    auto scene = panda::scene::Scene {};
    const auto camera = scene.createEntity({.name = "Camera"});
    ASSERT_TRUE(camera);
    ASSERT_TRUE(scene.setCamera(*camera, panda::rendering::PerspectiveLens {}));
    ASSERT_TRUE(scene.setActiveCamera(*camera));

    EXPECT_FALSE(scene.setEnvironment(panda::rendering::EnvironmentLighting {}));
    EXPECT_FALSE(scene.setSkybox(panda::resources::Texture {}));
    const auto unchanged = scene.createRenderView(1.0F);
    ASSERT_TRUE(unchanged);
    EXPECT_FALSE(unchanged->environment);
    EXPECT_FALSE(unchanged->skybox);

    ASSERT_TRUE(scene.setEnvironment(std::nullopt));
    ASSERT_TRUE(scene.setSkybox(std::nullopt));
    const auto clearedSnapshot = scene.createRenderView(1.0F);
    ASSERT_TRUE(clearedSnapshot);
    EXPECT_FALSE(clearedSnapshot->environment);
    EXPECT_FALSE(clearedSnapshot->skybox);
}

TEST(Scene, OmitsDeletedObjectsFromDocuments)
{
    auto scene = panda::scene::Scene {};
    const auto removed = scene.createEntity({.name = "Removed"});
    const auto retained = scene.createEntity({.name = "Retained"});
    ASSERT_TRUE(removed);
    ASSERT_TRUE(retained);
    const auto retainedId = scene.getObjectId(*retained);
    ASSERT_TRUE(retainedId);
    ASSERT_TRUE(scene.destroyEntity(*removed));

    const auto document = panda::scene::detail::SceneDocumentAdapter::toDocument(scene);

    ASSERT_TRUE(document);
    ASSERT_EQ(document->objects.size(), 1U);
    EXPECT_EQ(document->objects.front().id, *retainedId);
}

TEST(Scene, ExposesSettingsAndRegisteredMaterialOperations)
{
    auto scene = panda::scene::Scene {};
    const auto settings = panda::scene::SceneSettings {
        .ambientColor = {0.2F, 0.3F, 0.4F},
        .ambientIntensity = 0.5F,
        .environmentIntensity = 2.25F,
        .screenSpaceOcclusionEnabled = false,
        .requestedSampleCount = panda::rendering::SampleCount::Two,
        .backgroundColor = {0.6F, 0.7F, 0.8F}
    };
    ASSERT_TRUE(scene.setSettings(settings));
    EXPECT_EQ(scene.getSettings().ambientColor, settings.ambientColor);
    EXPECT_EQ(scene.getSettings().ambientIntensity, settings.ambientIntensity);
    EXPECT_EQ(scene.getSettings().environmentIntensity, settings.environmentIntensity);
    EXPECT_EQ(scene.getSettings().screenSpaceOcclusionEnabled, settings.screenSpaceOcclusionEnabled);
    EXPECT_EQ(scene.getSettings().requestedSampleCount, settings.requestedSampleCount);
    EXPECT_EQ(scene.getSettings().backgroundColor, settings.backgroundColor);

    const auto studioMaterial = scene.getMaterial(panda::scene::studioMaterialId);
    ASSERT_TRUE(studioMaterial);
    EXPECT_TRUE(studioMaterial->isCompatibleForInstancing(panda::rendering::createStudioMaterial()));

    auto material = panda::rendering::Material {};
    material.baseColor = {0.1F, 0.2F, 0.3F, 0.4F};
    const auto materialId = scene.createMaterial(material);
    ASSERT_TRUE(materialId);
    EXPECT_EQ(materialId->getValue(), 1U);
    const auto registered = scene.getMaterial(*materialId);
    ASSERT_TRUE(registered);
    EXPECT_EQ(registered->baseColor, material.baseColor);

    material.roughness = 0.25F;
    ASSERT_TRUE(scene.setMaterial(*materialId, material));
    EXPECT_FLOAT_EQ(scene.getMaterial(*materialId)->roughness, 0.25F);
    EXPECT_FALSE(scene.getMaterial(panda::scene::MaterialId {99}));
    EXPECT_FALSE(scene.setMaterial(panda::scene::MaterialId {99}, material));

    const auto object = scene.createEntity();
    ASSERT_TRUE(object);
    EXPECT_FALSE(scene.setEntityMaterial(*object, *materialId));
    EXPECT_FALSE(scene.setEntityMaterial(*object, panda::scene::MaterialId {99}));
}

TEST(SceneDocument, RejectsUnsupportedVersionsAndInvalidSettings)
{
    const auto invalidDocuments =
        std::array {[] {
                        auto document = validSceneDocument();
                        document.version = 3;
                        return document;
                    }(),
                    [] {
                        auto document = validSceneDocument();
                        document.settings.ambientColor.x = -1.0F;
                        return document;
                    }(),
                    [] {
                        auto document = validSceneDocument();
                        document.settings.ambientColor.x = std::numeric_limits<float>::quiet_NaN();
                        return document;
                    }(),
                    [] {
                        auto document = validSceneDocument();
                        document.settings.ambientIntensity = -1.0F;
                        return document;
                    }(),
                    [] {
                        auto document = validSceneDocument();
                        document.settings.ambientIntensity = std::numeric_limits<float>::infinity();
                        return document;
                    }(),
                    [] {
                        auto document = validSceneDocument();
                        document.settings.environmentIntensity = -1.0F;
                        return document;
                    }(),
                    [] {
                        auto document = validSceneDocument();
                        document.settings.environmentIntensity = std::numeric_limits<float>::infinity();
                        return document;
                    }(),
                    [] {
                        auto document = validSceneDocument();
                        document.settings.backgroundColor.z = -1.0F;
                        return document;
                    }(),
                    [] {
                        auto document = validSceneDocument();
                        document.settings.backgroundColor.z = std::numeric_limits<float>::infinity();
                        return document;
                    }(),
                    [] {
                        auto document = validSceneDocument();
                        // NOLINTNEXTLINE(clang-analyzer-optin.core.EnumCastOutOfRange) -- Test invalid serialized input.
                        document.settings.requestedSampleCount = static_cast<panda::rendering::SampleCount>(3);
                        return document;
                    }()};

    for (const auto& document : invalidDocuments)
    {
        expectInvalidDocument(document);
    }

    auto oneSampleDocument = validSceneDocument();
    oneSampleDocument.settings.requestedSampleCount = panda::rendering::SampleCount::One;
    EXPECT_TRUE(panda::scene::detail::SceneDocumentAdapter::fromDocument(oneSampleDocument));
}

TEST(SceneDocument, RejectsInvalidMaterialsAndObjectReferences)
{
    auto invalidDocuments = std::vector<panda::scene::detail::SceneDocument> {};
    const auto addInvalid = [&invalidDocuments](auto configure) {
        auto document = validSceneDocument();
        configure(document);
        invalidDocuments.push_back(std::move(document));
    };

    addInvalid([](auto& document) {
        document.materials.clear();
    });
    addInvalid([](auto& document) {
        document.materials.push_back(document.materials.front());
    });
    addInvalid([](auto& document) {
        // NOLINTNEXTLINE(clang-analyzer-optin.core.EnumCastOutOfRange) -- Test invalid serialized data.
        document.materials.front().model = static_cast<panda::rendering::MaterialModel>(255);
    });
    addInvalid([](auto& document) {
        document.materials.front().baseColor.x = -1.0F;
    });
    addInvalid([](auto& document) {
        document.materials.front().baseColor.w = std::numeric_limits<float>::quiet_NaN();
    });
    addInvalid([](auto& document) {
        document.materials.front().emissive.z = -1.0F;
    });
    addInvalid([](auto& document) {
        document.materials.front().emissive.z = std::numeric_limits<float>::quiet_NaN();
    });
    addInvalid([](auto& document) {
        document.materials.front().normalScale = std::numeric_limits<float>::infinity();
    });
    addInvalid([](auto& document) {
        document.materials.front().metallic = std::numeric_limits<float>::quiet_NaN();
    });
    addInvalid([](auto& document) {
        document.materials.front().roughness = std::numeric_limits<float>::infinity();
    });
    addInvalid([](auto& document) {
        document.materials.front().alphaCutoff = 2.0F;
    });
    addInvalid([](auto& document) {
        document.materials.front().alphaCutoff = std::numeric_limits<float>::quiet_NaN();
    });
    addInvalid([](auto& document) {
        document.materials.front().alphaCutoff = -0.1F;
    });
    addInvalid([](auto& document) {
        document.materials.front().occlusionStrength = std::numeric_limits<float>::quiet_NaN();
    });
    addInvalid([](auto& document) {
        // NOLINTNEXTLINE(clang-analyzer-optin.core.EnumCastOutOfRange) -- Test invalid serialized data.
        document.materials.front().renderFace = static_cast<panda::rendering::RenderFace>(255);
    });
    addInvalid([](auto& document) {
        // NOLINTNEXTLINE(clang-analyzer-optin.core.EnumCastOutOfRange) -- Test invalid serialized data.
        document.materials.front().alphaMode = static_cast<panda::rendering::AlphaMode>(255);
    });
    addInvalid([](auto& document) {
        document.objects.push_back(document.objects.front());
    });
    addInvalid([](auto& document) {
        auto mesh = panda::scene::detail::SceneMeshDocument {};
        mesh.materialId = panda::scene::MaterialId {99};
        document.objects.front().mesh = mesh;
    });
    addInvalid([](auto& document) {
        auto mesh = panda::scene::detail::SceneMeshDocument {};
        mesh.tint = {-1.0F, 1.0F, 1.0F, 1.0F};
        document.objects.front().mesh = mesh;
    });
    addInvalid([](auto& document) {
        auto mesh = panda::scene::detail::SceneMeshDocument {};
        mesh.tint = {std::numeric_limits<float>::infinity(), 1.0F, 1.0F, 1.0F};
        document.objects.front().mesh = mesh;
    });
    addInvalid([](auto& document) {
        document.activeCameraId = panda::scene::ObjectId {1};
    });
    addInvalid([](auto& document) {
        document.objects.front().parentId = panda::scene::ObjectId {99};
    });
    addInvalid([](auto& document) {
        document.objects.front().parentId = panda::scene::ObjectId {2};
        auto child = panda::scene::detail::SceneObjectDocument {};
        child.id = panda::scene::ObjectId {2};
        child.parentId = panda::scene::ObjectId {1};
        document.objects.push_back(child);
    });

    for (const auto& document : invalidDocuments)
    {
        expectInvalidDocument(document);
    }
}

TEST(SceneDocument, RejectsInvalidComponentsAndMissingResources)
{
    auto invalidDocuments = std::vector<panda::scene::detail::SceneDocument> {};
    const auto addInvalid = [&invalidDocuments](auto configure) {
        auto document = validSceneDocument();
        configure(document);
        invalidDocuments.push_back(std::move(document));
    };

    addInvalid([](auto& document) {
        document.objects.front().localTransform.position.x = std::numeric_limits<float>::quiet_NaN();
    });
    addInvalid([](auto& document) {
        document.objects.front().camera = panda::rendering::PerspectiveLens {.verticalFieldOfViewRadians = 0.0F};
    });
    addInvalid([](auto& document) {
        document.objects.front().camera = panda::rendering::OrthographicLens {.height = 0.0F};
    });
    addInvalid([](auto& document) {
        document.objects.front().light =
            panda::rendering::PointLightSettings {.rangeMeters = 0.0F, .shadow = std::nullopt};
    });
    addInvalid([](auto& document) {
        document.materials.front().baseColorTextureAssetId = panda::scene::detail::AssetId {17};
    });
    addInvalid([](auto& document) {
        document.materials.front().shaderProgramAssetId = panda::scene::detail::AssetId {17};
    });
    addInvalid([](auto& document) {
        auto mesh = panda::scene::detail::SceneMeshDocument {};
        mesh.assetId = panda::scene::detail::AssetId {17};
        document.objects.front().mesh = mesh;
    });
    addInvalid([](auto& document) {
        document.environment = panda::scene::detail::SceneEnvironmentDocument {
            .diffuseIrradianceAssetId = panda::scene::detail::AssetId {17},
            .specularRadianceAssetId = panda::scene::detail::AssetId {18}};
    });
    addInvalid([](auto& document) {
        document.skyboxAssetId = panda::scene::detail::AssetId {17};
    });

    for (const auto& document : invalidDocuments)
    {
        expectInvalidDocument(document);
    }

    auto document = validSceneDocument();
    const auto invalidAsset = panda::scene::detail::SceneAssets {
        {.id = panda::scene::detail::AssetId {0}, .resource = panda::resources::Mesh {}}
    };
    const auto rejected = panda::scene::detail::SceneDocumentAdapter::fromDocument(document, invalidAsset);
    ASSERT_FALSE(rejected);
    EXPECT_EQ(rejected.error().code, panda::ErrorCode::InvalidArgument);

    const auto invalidResource = panda::scene::detail::SceneAssets {
        {.id = panda::scene::detail::AssetId {17}, .resource = panda::resources::Mesh {}}
    };
    const auto rejectedResource = panda::scene::detail::SceneDocumentAdapter::fromDocument(document, invalidResource);
    ASSERT_FALSE(rejectedResource);
    EXPECT_EQ(rejectedResource.error().code, panda::ErrorCode::InvalidArgument);
}

TEST(Scene, DoesNotExportApplicationShaderBindingsOrInvalidResources)
{
    auto scene = panda::scene::Scene {};
    auto material = panda::rendering::Material {};
    material.shaderResources = panda::rendering::ShaderResources {std::vector {panda::rendering::ShaderResourceBinding {
        .name = "applicationData",
        .resource = panda::rendering::ShaderUniformBlock {.bytes = {std::byte {1}}}}}};
    ASSERT_TRUE(scene.createMaterial(std::move(material)));
    const auto shaderBindings = panda::scene::detail::SceneDocumentAdapter::toDocument(scene);
    ASSERT_FALSE(shaderBindings);
    EXPECT_EQ(shaderBindings.error().code, panda::ErrorCode::NotSerializable);

    auto invalidMaterialScene = panda::scene::Scene {};
    auto invalidMaterial = panda::rendering::Material {};
    invalidMaterial.baseColor.x = -1.0F;
    ASSERT_TRUE(invalidMaterialScene.createMaterial(invalidMaterial));
    const auto materialValues = panda::scene::detail::SceneDocumentAdapter::toDocument(invalidMaterialScene);
    ASSERT_FALSE(materialValues);
    EXPECT_EQ(materialValues.error().code, panda::ErrorCode::NotSerializable);
}
