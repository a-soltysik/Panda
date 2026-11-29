#include <gtest/gtest.h>

#include <optional>
#include <panda/base/Error.hpp>
#include <panda/rendering/RenderView.hpp>
#include <panda/resources/Texture.hpp>
#include <panda/scene/Scene.hpp>
#include <tuple>
#include <utility>

TEST(Scene, ConstructsAndPreparesRenderView)
{
    auto scene = std::optional<panda::scene::Scene> {std::in_place};

    const auto missingCamera = scene->createRenderView(1.0F);
    ASSERT_FALSE(missingCamera);
    EXPECT_EQ(missingCamera.error().code, panda::ErrorCode::InvalidArgument);

    const auto camera = scene->createEntity({.name = "Camera"});
    ASSERT_TRUE(camera);
    ASSERT_TRUE(scene->setCamera(*camera, panda::scene::PerspectiveCamera {}));
    ASSERT_TRUE(scene->setActiveCamera(*camera));
    EXPECT_FALSE(scene->createRenderView(0.0F));

    const auto view = scene->createRenderView(1.0F);
    ASSERT_TRUE(view);
    EXPECT_TRUE(view->meshes.empty());
    EXPECT_TRUE(view->lights.empty());
    EXPECT_FALSE(view->environment);
    EXPECT_FALSE(view->skybox);

    auto moved = std::move(*scene);
    EXPECT_DEATH(std::ignore = scene->createEntity(), "Cannot use a moved-from Scene");
    EXPECT_DEATH(std::ignore = scene->createRenderView(1.0F), "Cannot use a moved-from Scene");
    EXPECT_TRUE(moved.isAlive(*camera));
    EXPECT_TRUE(moved.createRenderView(1.0F));
}

TEST(Scene, ConvertsToAndFromAHandleFreeDocument)
{
    auto original = panda::scene::Scene {};
    auto camera = original.createEntity({.name = "Camera", .transform = {.position = {0.0F, 1.0F, 2.0F}}});
    ASSERT_TRUE(camera);
    ASSERT_TRUE(original.setCamera(*camera, panda::scene::PerspectiveCamera {}));
    ASSERT_TRUE(original.setActiveCamera(*camera));
    auto object = original.createEntity({.name = "Object"});
    ASSERT_TRUE(object);
    ASSERT_TRUE(original.setParent(*object, *camera));

    auto document = original.toDocument();
    ASSERT_TRUE(document) << document.error().message;
    EXPECT_EQ(document->documentId, original.getDocumentId());
    ASSERT_EQ(document->objects.size(), 2);

    auto reconstructed = panda::scene::Scene::fromDocument(*document);
    ASSERT_TRUE(reconstructed) << reconstructed.error().message;
    EXPECT_EQ(reconstructed->getDocumentId(), original.getDocumentId());
    const auto cameraId = original.getObjectId(*camera);
    const auto objectId = original.getObjectId(*object);
    ASSERT_TRUE(cameraId);
    ASSERT_TRUE(objectId);
    EXPECT_TRUE(reconstructed->findEntity(*cameraId));
    EXPECT_TRUE(reconstructed->findEntity(*objectId));
    const auto savedAgain = reconstructed->toDocument();
    ASSERT_TRUE(savedAgain) << savedAgain.error().message;
    EXPECT_EQ(savedAgain->objects.size(), document->objects.size());
}

TEST(Scene, RejectsInvalidHierarchyAndUnresolvedMeshAssets)
{
    auto document = panda::scene::SceneDocument {};
    document.materials.emplace_back();
    auto parent = panda::scene::SceneObjectDocument {};
    parent.id = panda::scene::ObjectId {1};
    parent.parentId = panda::scene::ObjectId {2};
    auto child = panda::scene::SceneObjectDocument {};
    child.id = *parent.parentId;
    child.parentId = parent.id;
    document.objects = {parent, child};
    const auto cycle = panda::scene::Scene::fromDocument(document);
    ASSERT_FALSE(cycle);
    EXPECT_EQ(cycle.error().code, panda::ErrorCode::InvalidArgument);

    document.objects.clear();
    auto meshObject = panda::scene::SceneObjectDocument {};
    meshObject.id = panda::scene::ObjectId {3};
    meshObject.mesh = panda::scene::SceneMeshDocument {.assetId = panda::scene::AssetId {17},
                                                       .materialId = panda::scene::MaterialId {0}};
    document.objects.push_back(meshObject);
    const auto missingMesh = panda::scene::Scene::fromDocument(document);
    ASSERT_FALSE(missingMesh);
    EXPECT_EQ(missingMesh.error().code, panda::ErrorCode::InvalidArgument);
}

TEST(Scene, CopiesEnvironmentAndSkyboxIntoRenderSnapshots)
{
    auto scene = panda::scene::Scene {};
    const auto camera = scene.createEntity({.name = "Camera"});
    ASSERT_TRUE(camera);
    ASSERT_TRUE(scene.setCamera(*camera, panda::scene::PerspectiveCamera {}));
    ASSERT_TRUE(scene.setActiveCamera(*camera));

    scene.setEnvironment(panda::EnvironmentLighting {});
    scene.setSkybox(panda::Texture {});
    const auto snapshot = scene.createRenderView(1.0F);
    ASSERT_TRUE(snapshot);
    EXPECT_TRUE(snapshot->environment);
    EXPECT_TRUE(snapshot->skybox);

    scene.setEnvironment(std::nullopt);
    scene.setSkybox(std::nullopt);
    const auto clearedSnapshot = scene.createRenderView(1.0F);
    ASSERT_TRUE(clearedSnapshot);
    EXPECT_FALSE(clearedSnapshot->environment);
    EXPECT_FALSE(clearedSnapshot->skybox);
    EXPECT_TRUE(snapshot->environment);
    EXPECT_TRUE(snapshot->skybox);
}
