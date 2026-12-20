#include <glm/ext/matrix_float4x4.hpp>
#include <memory>
#include <optional>
#include <panda/Error.hpp>
#include <panda/diagnostics/Assert.hpp>
#include <panda/math/Transform.hpp>
#include <panda/rendering/Camera.hpp>
#include <panda/rendering/RenderView.hpp>
#include <panda/resources/Texture.hpp>
#include <panda/scene/Entity.hpp>
#include <panda/scene/ObjectId.hpp>
#include <panda/scene/Scene.hpp>
#include <string>
#include <utility>

#include "SceneState.hpp"

namespace panda::scene
{
Scene::Scene()
    : _state {std::make_unique<detail::SceneState>()}
{
}

Scene::Scene(Scene&& other) noexcept = default;

auto Scene::operator=(Scene&& other) noexcept -> Scene& = default;

Scene::~Scene() = default;

auto Scene::isValid() const noexcept -> bool
{
    return _state != nullptr;
}

auto Scene::createEntity(const EntityDesc& description) -> Result<Entity>
{
    return expect(_state, "Cannot use a moved-from Scene").createEntity(description);
}

auto Scene::createEntity(ObjectId objectId, const EntityDesc& description) -> Result<Entity>
{
    return expect(_state, "Cannot use a moved-from Scene").createEntity(objectId, description);
}

auto Scene::getObjectId(const Entity& entity) const -> Result<ObjectId>
{
    return expect(_state, "Cannot use a moved-from Scene").getObjectId(entity);
}

auto Scene::findEntity(ObjectId objectId) const -> std::optional<Entity>
{
    return expect(_state, "Cannot use a moved-from Scene").findEntity(objectId);
}

auto Scene::getDocumentId() const -> DocumentId
{
    return expect(_state, "Cannot use a moved-from Scene").getDocumentId();
}

auto Scene::getSettings() const -> SceneSettings
{
    return expect(_state, "Cannot use a moved-from Scene").getSettings();
}

auto Scene::setSettings(const SceneSettings& settings) -> Result<void>
{
    return expect(_state, "Cannot use a moved-from Scene").setSettings(settings);
}

auto Scene::createMaterial(panda::rendering::Material material) -> Result<MaterialId>
{
    return expect(_state, "Cannot use a moved-from Scene").createMaterial(std::move(material));
}

auto Scene::getMaterial(MaterialId materialId) const -> Result<panda::rendering::Material>
{
    return expect(_state, "Cannot use a moved-from Scene").getMaterial(materialId);
}

auto Scene::setMaterial(MaterialId materialId, panda::rendering::Material material) -> Result<void>
{
    return expect(_state, "Cannot use a moved-from Scene").setMaterial(materialId, std::move(material));
}

auto Scene::setEntityMaterial(const Entity& entity, MaterialId materialId) -> Result<void>
{
    return expect(_state, "Cannot use a moved-from Scene").setEntityMaterial(entity, materialId);
}

auto Scene::cloneAndAssignMaterial(const Entity& entity) -> Result<MaterialId>
{
    return expect(_state, "Cannot use a moved-from Scene").cloneAndAssignMaterial(entity);
}

auto Scene::isAlive(const Entity& entity) const noexcept -> bool
{
    return expect(_state, "Cannot use a moved-from Scene").isAlive(entity);
}

auto Scene::getLocalTransform(const Entity& entity) const -> Result<panda::math::Transform>
{
    return expect(_state, "Cannot use a moved-from Scene").getLocalTransform(entity);
}

auto Scene::getName(const Entity& entity) const -> Result<std::string>
{
    return expect(_state, "Cannot use a moved-from Scene").getName(entity);
}

auto Scene::setName(const Entity& entity, std::string name) -> Result<void>
{
    return expect(_state, "Cannot use a moved-from Scene").setName(entity, std::move(name));
}

auto Scene::setLocalTransform(const Entity& entity, const panda::math::Transform& transform) -> Result<void>
{
    return expect(_state, "Cannot use a moved-from Scene").setLocalTransform(entity, transform);
}

auto Scene::getWorldMatrix(const Entity& entity) -> Result<glm::mat4>
{
    return expect(_state, "Cannot use a moved-from Scene").getWorldMatrix(entity);
}

auto Scene::setWorldTransform(const Entity& entity, const panda::math::Transform& transform) -> Result<void>
{
    return expect(_state, "Cannot use a moved-from Scene").setWorldTransform(entity, transform);
}

auto Scene::getParent(const Entity& entity) const -> Result<std::optional<Entity>>
{
    return expect(_state, "Cannot use a moved-from Scene").getParent(entity);
}

auto Scene::setParent(const Entity& entity, const std::optional<Entity>& parent, ReparentMode mode) -> Result<void>
{
    return expect(_state, "Cannot use a moved-from Scene").setParent(entity, parent, mode);
}

auto Scene::destroyEntity(const Entity& entity) -> Result<void>
{
    return expect(_state, "Cannot use a moved-from Scene").destroyEntity(entity);
}

auto Scene::destroySubtree(const Entity& entity) -> Result<void>
{
    return expect(_state, "Cannot use a moved-from Scene").destroySubtree(entity);
}

auto Scene::setMesh(const Entity& entity, std::optional<MeshComponent> mesh) -> Result<void>
{
    return expect(_state, "Cannot use a moved-from Scene").setMesh(entity, std::move(mesh));
}

auto Scene::setCamera(const Entity& entity, std::optional<panda::rendering::CameraLens> camera) -> Result<void>
{
    return expect(_state, "Cannot use a moved-from Scene").setCamera(entity, camera);
}

auto Scene::setLight(const Entity& entity, std::optional<panda::scene::Light> light) -> Result<void>
{
    return expect(_state, "Cannot use a moved-from Scene").setLight(entity, light);
}

auto Scene::setEnvironment(std::optional<panda::rendering::EnvironmentLighting> environment) -> Result<void>
{
    return expect(_state, "Cannot use a moved-from Scene").setEnvironment(std::move(environment));
}

auto Scene::setSkybox(std::optional<panda::resources::Texture> skybox) -> Result<void>
{
    return expect(_state, "Cannot use a moved-from Scene").setSkybox(std::move(skybox));
}

auto Scene::setVisible(const Entity& entity, bool visible) -> Result<void>
{
    return expect(_state, "Cannot use a moved-from Scene").setVisible(entity, visible);
}

auto Scene::setActiveCamera(std::optional<Entity> entity) -> Result<void>
{
    return expect(_state, "Cannot use a moved-from Scene").setActiveCamera(std::move(entity));
}

auto Scene::getObjectSnapshot(const Entity& entity) const -> Result<SceneSnapshot::Object>
{
    return expect(_state, "Cannot use a moved-from Scene").getObjectSnapshot(entity);
}

auto Scene::getSnapshot() const -> SceneSnapshot
{
    return expect(_state, "Cannot use a moved-from Scene").getSnapshot();
}

auto Scene::createRenderView(float aspectRatio) -> Result<panda::rendering::RenderView>
{
    return expect(_state, "Cannot use a moved-from Scene").createRenderView(aspectRatio);
}
}
