#include "SceneState.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <glm/ext/matrix_float4x4.hpp>
#include <glm/ext/vector_float3.hpp>
#include <glm/ext/vector_float4.hpp>
#include <glm/gtc/constants.hpp>
#include <glm/vector_relational.hpp>
#include <iterator>
#include <limits>
#include <optional>
#include <panda/Error.hpp>
#include <panda/Overloaded.hpp>
#include <panda/diagnostics/Assert.hpp>
#include <panda/geometry/Geometry.hpp>
#include <panda/math/Projection.hpp>
#include <panda/math/Transform.hpp>
#include <panda/rendering/Camera.hpp>
#include <panda/rendering/RenderView.hpp>
#include <panda/resources/PixelFormat.hpp>
#include <panda/resources/Texture.hpp>
#include <panda/scene/Entity.hpp>
#include <panda/scene/ObjectId.hpp>
#include <panda/scene/Scene.hpp>
#include <random>
#include <ranges>
#include <utility>
#include <variant>
#include <vector>

#include "Math.hpp"
#include "SceneRenderViewBuilder.hpp"
#include "SceneTransformMath.hpp"

namespace panda::scene::detail
{
using ::panda::detail::isFinite;

namespace
{
auto transformError() -> Error
{
    return makeError(ErrorCode::InvalidArgument, "Entity handle is stale or belongs to another Scene");
}

auto validateCamera(const panda::rendering::PerspectiveLens& camera) -> Result<void>
{
    const auto projection = panda::math::createPerspectiveProjection(camera.verticalFieldOfViewRadians,
                                                                     1.0F,
                                                                     camera.nearPlane,
                                                                     camera.farPlane);
    if (!projection)
    {
        return std::unexpected {projection.error()};
    }
    return {};
}

auto validateCamera(const panda::rendering::OrthographicLens& camera) -> Result<void>
{
    const auto projection =
        panda::math::createOrthographicProjection(camera.height, 1.0F, camera.nearPlane, camera.farPlane);
    if (!projection)
    {
        return std::unexpected {projection.error()};
    }
    return {};
}

auto validateCamera(const std::optional<panda::rendering::CameraLens>& camera) -> Result<void>
{
    if (!camera)
    {
        return {};
    }
    return std::visit(::panda::detail::Overloaded {[](const panda::rendering::PerspectiveLens& lens) {
                                                       return validateCamera(lens);
                                                   },
                                                   [](const panda::rendering::OrthographicLens& lens) {
                                                       return validateCamera(lens);
                                                   }},
                      *camera);
}

auto isValidLightColorAndIntensity(glm::vec3 color, float intensity) -> bool
{
    return isFinite(color) && std::isfinite(intensity) && intensity >= 0.0F &&
           !glm::any(glm::lessThan(color, glm::vec3 {0.0F}));
}

auto isValidLightRange(float range) -> bool
{
    return std::isfinite(range) && range > 0.0F;
}

auto isValidSpotCone(float inner, float outer) -> bool
{
    return std::isfinite(inner) && std::isfinite(outer) && inner >= 0.0F && outer > inner &&
           outer <= glm::half_pi<float>();
}

auto isValidShadowSettings(const std::optional<panda::rendering::ShadowSettings>& shadow) -> bool
{
    if (!shadow)
    {
        return true;
    }
    constexpr auto resolutions = std::array {256U, 512U, 1024U, 2048U};
    return (!shadow->resolution || std::ranges::find(resolutions, *shadow->resolution) != resolutions.end()) &&
           std::isfinite(shadow->depthBias) && shadow->depthBias >= 0.0F && std::isfinite(shadow->normalOffset) &&
           shadow->normalOffset >= 0.0F;
}

auto isValidLightData(const panda::rendering::DirectionalLightSettings& light) -> bool
{
    return isValidLightColorAndIntensity(light.color, light.intensity) && isValidShadowSettings(light.shadow) &&
           (!light.shadow || (std::isfinite(light.shadowCoverageMeters) && light.shadowCoverageMeters > 0.0F));
}

auto isValidLightData(const panda::rendering::PointLightSettings& light) -> bool
{
    return isValidLightColorAndIntensity(light.color, light.intensity) && isValidLightRange(light.rangeMeters) &&
           isValidShadowSettings(light.shadow);
}

auto isValidLightData(const panda::rendering::SpotLightSettings& light) -> bool
{
    return isValidLightColorAndIntensity(light.color, light.intensity) && isValidLightRange(light.rangeMeters) &&
           isValidSpotCone(light.innerConeAngleRadians, light.outerConeAngleRadians) &&
           isValidShadowSettings(light.shadow);
}

auto isValidSceneLight(const panda::scene::Light& light) -> bool
{
    return std::visit(::panda::detail::Overloaded {[](const panda::rendering::DirectionalLightSettings& value) {
                                                       return isValidLightData(value);
                                                   },
                                                   [](const panda::rendering::PointLightSettings& value) {
                                                       return isValidLightData(value);
                                                   },
                                                   [](const panda::rendering::SpotLightSettings& value) {
                                                       return isValidLightData(value);
                                                   }},
                      light);
}

auto isEnvironmentMap(const panda::resources::Texture& texture) -> bool
{
    return texture.isValid() && texture.getType() == panda::resources::TextureType::CubeMap &&
           texture.getFormat() == panda::resources::PixelFormat::Rgba16Float &&
           (texture.getUsage() & panda::resources::TextureUsage::Sampled) == panda::resources::TextureUsage::Sampled;
}

auto generateDocumentId() -> DocumentId
{
    auto source = std::random_device {};
    auto distribution = std::uniform_int_distribution<std::uint64_t> {};
    return DocumentId {distribution(source)};
}
}

SceneState::SceneState()
    : _documentId {generateDocumentId()}
{
}

auto SceneState::getDocumentId() const -> DocumentId
{
    return _documentId;
}

auto SceneState::getSettings() const -> SceneSettings
{
    return _settings;
}

auto SceneState::setSettings(const SceneSettings& settings) -> Result<void>
{
    if (!isFinite(settings.ambientColor) || glm::any(glm::lessThan(settings.ambientColor, glm::vec3 {0.0F})) ||
        !std::isfinite(settings.ambientIntensity) || settings.ambientIntensity < 0.0F ||
        !std::isfinite(settings.environmentIntensity) || settings.environmentIntensity < 0.0F ||
        !isFinite(settings.backgroundColor) || glm::any(glm::lessThan(settings.backgroundColor, glm::vec3 {0.0F})) ||
        (settings.requestedSampleCount != panda::rendering::SampleCount::One &&
         settings.requestedSampleCount != panda::rendering::SampleCount::Two &&
         settings.requestedSampleCount != panda::rendering::SampleCount::Four))
    {
        return std::unexpected {makeError(ErrorCode::InvalidArgument, "Scene settings are invalid")};
    }
    _settings = settings;
    return {};
}

auto SceneState::createMaterial(panda::rendering::Material material) -> Result<MaterialId>
{
    auto candidate = _nextMaterialId.getValue();
    while (_materials.contains(candidate))
    {
        if (candidate == std::numeric_limits<std::uint64_t>::max())
        {
            return std::unexpected {makeError(ErrorCode::ResourceExhausted, "Scene material ID space is exhausted")};
        }
        ++candidate;
    }
    const auto materialId = MaterialId {candidate};
    _nextMaterialId = MaterialId {candidate == std::numeric_limits<std::uint64_t>::max() ? 1U : candidate + 1U};
    _materials.emplace(materialId.getValue(), std::move(material));
    return materialId;
}

auto SceneState::getMaterial(MaterialId materialId) const -> Result<panda::rendering::Material>
{
    const auto material = _materials.find(materialId.getValue());
    if (material == _materials.end())
    {
        return std::unexpected {makeError(ErrorCode::InvalidArgument, "Scene material ID is unknown")};
    }
    return material->second;
}

auto SceneState::setMaterial(MaterialId materialId, panda::rendering::Material material) -> Result<void>
{
    const auto found = _materials.find(materialId.getValue());
    if (found == _materials.end())
    {
        return std::unexpected {makeError(ErrorCode::InvalidArgument, "Scene material ID is unknown")};
    }
    found->second = std::move(material);
    return {};
}

auto SceneState::setEntityMaterial(const Entity& entity, MaterialId materialId) -> Result<void>
{
    auto index = resolve(entity);
    if (!index)
    {
        return std::unexpected {index.error()};
    }
    auto& mesh = slotAt(*index).mesh;
    if (!mesh || !_materials.contains(materialId.getValue()))
    {
        return std::unexpected {makeError(ErrorCode::InvalidArgument, "Scene material or mesh is unavailable")};
    }
    mesh.value().materialId = materialId;
    return {};
}

auto SceneState::findAvailableMaterialId() const -> Result<MaterialId>
{
    auto candidate = _nextMaterialId.getValue();
    while (_materials.contains(candidate))
    {
        if (candidate == std::numeric_limits<std::uint64_t>::max())
        {
            return std::unexpected {makeError(ErrorCode::ResourceExhausted, "Scene material ID space is exhausted")};
        }
        ++candidate;
    }
    return MaterialId {candidate};
}

auto SceneState::cloneAndAssignMaterial(const Entity& entity) -> Result<MaterialId>
{
    auto index = resolve(entity);
    if (!index)
    {
        return std::unexpected {index.error()};
    }
    auto& mesh = slotAt(*index).mesh;
    if (!mesh)
    {
        return std::unexpected {makeError(ErrorCode::InvalidArgument, "Scene object has no mesh material to clone")};
    }
    const auto material = _materials.find(mesh->materialId.getValue());
    if (material == _materials.end())
    {
        return std::unexpected {makeError(ErrorCode::BackendFailure, "Scene mesh refers to an unknown material")};
    }
    const auto materialId = findAvailableMaterialId();
    if (!materialId)
    {
        return std::unexpected {materialId.error()};
    }
    _materials.emplace(materialId->getValue(), material->second);
    mesh->materialId = *materialId;
    _nextMaterialId = MaterialId {
        materialId->getValue() == std::numeric_limits<std::uint64_t>::max() ? 1U : materialId->getValue() + 1U};
    return *materialId;
}

auto SceneState::createEntity(const EntityDesc& description) -> Result<Entity>
{
    auto validated = validateTransform(description.localTransform);
    if (!validated)
    {
        return std::unexpected {validated.error()};
    }
    return insertEntity(generateObjectId(), description, *validated);
}

auto SceneState::createEntity(ObjectId objectId, const EntityDesc& description) -> Result<Entity>
{
    auto validated = validateTransform(description.localTransform);
    if (!validated)
    {
        return std::unexpected {validated.error()};
    }
    return insertEntity(objectId, description, *validated);
}

auto SceneState::insertEntity(ObjectId objectId,
                              const EntityDesc& description,
                              const std::pair<panda::math::Transform, glm::mat4>& validatedTransform) -> Result<Entity>
{
    if (_objectSlots.contains(objectId))
    {
        return std::unexpected {makeError(ErrorCode::InvalidArgument, "Scene already used this ObjectId")};
    }
    auto slotIndex = allocateSlot();
    auto& slot = slotAt(slotIndex);
    slot = Slot {.name = description.name,
                 .objectId = objectId,
                 .local = validatedTransform.first,
                 .localMatrix = validatedTransform.second,
                 .worldMatrix = validatedTransform.second,
                 .parent = std::nullopt,
                 .children = {},
                 .reuseCount = slot.reuseCount,
                 .alive = true,
                 .dirty = false,
                 .mesh = std::nullopt,
                 .camera = std::nullopt,
                 .light = std::nullopt};
    _objectSlots.emplace(objectId, slotIndex);
    return makeEntity(slotIndex);
}

auto SceneState::generateObjectId() -> ObjectId
{
    auto candidate = _nextObjectId;
    while (_objectSlots.contains(candidate))
    {
        _nextObjectId = ObjectId {_nextObjectId.getValue() + 1U};
        candidate = _nextObjectId;
    }
    _nextObjectId = ObjectId {_nextObjectId.getValue() + 1U};
    return candidate;
}

auto SceneState::makeEntity(std::size_t index) const -> Entity
{
    auto entity = Entity {};
    entity._scene = _identity;
    entity._slot = index;
    entity._slotReuseCount = slotAt(index).reuseCount;
    return entity;
}

auto SceneState::allocateSlot() -> std::size_t
{
    if (!_freeSlots.empty())
    {
        const auto slot = _freeSlots.back();
        _freeSlots.pop_back();
        return slot;
    }
    _slots.emplace_back();
    return _slots.size() - 1;
}

auto SceneState::isAlive(const Entity& entity) const noexcept -> bool
{
    const auto identity = entity._scene.lock();
    return identity && identity.get() == _identity.get() && entity._slot < _slots.size() &&
           slotAt(entity._slot).alive && slotAt(entity._slot).reuseCount == entity._slotReuseCount;
}

auto SceneState::getObjectId(const Entity& entity) const -> Result<ObjectId>
{
    auto slot = resolve(entity);
    if (!slot)
    {
        return std::unexpected {slot.error()};
    }
    const auto& objectId = slotAt(*slot).objectId;
    return ::panda::expect(objectId, "Live Scene entity is missing its ObjectId");
}

auto SceneState::findEntity(ObjectId objectId) const -> std::optional<Entity>
{
    const auto found = _objectSlots.find(objectId);
    if (found == _objectSlots.end())
    {
        return std::nullopt;
    }
    if (!found->second.has_value())
    {
        return std::nullopt;
    }
    return makeEntity(found->second.value());
}

auto SceneState::getLocalTransform(const Entity& entity) const -> Result<panda::math::Transform>
{
    auto slot = resolve(entity);
    if (!slot)
    {
        return std::unexpected {slot.error()};
    }
    return slotAt(*slot).local;
}

auto SceneState::getName(const Entity& entity) const -> Result<std::string>
{
    auto slot = resolve(entity);
    if (!slot)
    {
        return std::unexpected {slot.error()};
    }
    return slotAt(*slot).name;
}

auto SceneState::setName(const Entity& entity, std::string name) -> Result<void>
{
    auto slot = resolve(entity);
    if (!slot)
    {
        return std::unexpected {slot.error()};
    }
    slotAt(*slot).name = std::move(name);
    return {};
}

auto SceneState::setLocalTransform(const Entity& entity, const panda::math::Transform& transform) -> Result<void>
{
    auto slotIndex = resolve(entity);
    if (!slotIndex)
    {
        return std::unexpected {slotIndex.error()};
    }
    auto validated = validateTransform(transform);
    if (!validated)
    {
        return std::unexpected {validated.error()};
    }
    auto& slot = slotAt(*slotIndex);
    auto parentWorld = getParentWorld(slot.parent);
    if (!parentWorld)
    {
        return std::unexpected {parentWorld.error()};
    }
    if (!isFinite(*parentWorld * validated->second))
    {
        return std::unexpected {makeError(ErrorCode::InvalidArgument, "World transform is not representable")};
    }
    slot.local = validated->first;
    slot.localMatrix = validated->second;
    markDirty(*slotIndex);
    return {};
}

auto SceneState::getWorldMatrix(const Entity& entity) -> Result<glm::mat4>
{
    auto slot = resolve(entity);
    if (!slot)
    {
        return std::unexpected {slot.error()};
    }
    auto updated = updateWorld(*slot);
    if (!updated)
    {
        return std::unexpected {updated.error()};
    }
    return slotAt(*slot).worldMatrix;
}

auto SceneState::setWorldTransform(const Entity& entity, const panda::math::Transform& transform) -> Result<void>
{
    auto slotIndex = resolve(entity);
    if (!slotIndex)
    {
        return std::unexpected {slotIndex.error()};
    }
    auto world = validateTransform(transform);
    if (!world)
    {
        return std::unexpected {world.error()};
    }
    auto local = preserveWorld(world->second, slotAt(*slotIndex).parent);
    if (!local)
    {
        return std::unexpected {local.error()};
    }
    return setLocalTransform(entity, local->first);
}

auto SceneState::getParent(const Entity& entity) const -> Result<std::optional<Entity>>
{
    auto slotIndex = resolve(entity);
    if (!slotIndex)
    {
        return std::unexpected {slotIndex.error()};
    }
    const auto parent = slotAt(*slotIndex).parent;
    if (!parent)
    {
        return std::optional<Entity> {};
    }
    return std::optional<Entity> {makeEntity(*parent)};
}

auto SceneState::setParent(const Entity& entity, const std::optional<Entity>& parent, ReparentMode mode) -> Result<void>
{
    auto childIndex = resolve(entity);
    if (!childIndex)
    {
        return std::unexpected {childIndex.error()};
    }
    auto parentIndex = resolveParent(parent);
    if (!parentIndex)
    {
        return std::unexpected {parentIndex.error()};
    }
    if ((mode != ReparentMode::KeepLocal && mode != ReparentMode::KeepWorld) ||
        wouldCreateCycle(*childIndex, *parentIndex))
    {
        return std::unexpected {makeError(ErrorCode::InvalidArgument, "Invalid reparent mode or hierarchy cycle")};
    }
    auto local = localAfterReparent(*childIndex, *parentIndex, mode);
    if (!local)
    {
        return std::unexpected {local.error()};
    }
    attach(*childIndex, *parentIndex, local->first, local->second);
    markDirty(*childIndex);
    return {};
}

auto SceneState::destroyEntity(const Entity& entity) -> Result<void>
{
    auto slot = resolve(entity);
    if (!slot)
    {
        return std::unexpected {slot.error()};
    }
    if (!slotAt(*slot).children.empty())
    {
        return std::unexpected {makeError(ErrorCode::InvalidArgument, "Cannot delete a scene object with children")};
    }
    destroySlot(*slot);
    return {};
}

auto SceneState::destroySubtree(const Entity& entity) -> Result<void>
{
    auto root = resolve(entity);
    if (!root)
    {
        return std::unexpected {root.error()};
    }
    auto pending = std::vector<std::size_t> {*root};
    if (const auto parent = slotAt(*root).parent)
    {
        std::erase(slotAt(*parent).children, *root);
    }
    while (!pending.empty())
    {
        const auto current = pending.back();
        pending.pop_back();
        auto children = std::move(slotAt(current).children);
        pending.insert(pending.end(), children.begin(), children.end());
        slotAt(current).parent.reset();
        destroySlot(current);
    }
    return {};
}

auto SceneState::resolve(const Entity& entity) const -> Result<std::size_t>
{
    if (!isAlive(entity))
    {
        return std::unexpected {transformError()};
    }
    return entity._slot;
}

auto SceneState::slotAt(std::size_t index) -> Slot&
{
    ::panda::expect(index < _slots.size(), "Scene slot index is out of range");
    return *std::next(_slots.begin(), static_cast<std::ptrdiff_t>(index));
}

auto SceneState::slotAt(std::size_t index) const -> const Slot&
{
    ::panda::expect(index < _slots.size(), "Scene slot index is out of range");
    return *std::next(_slots.begin(), static_cast<std::ptrdiff_t>(index));
}

auto SceneState::resolveParent(const std::optional<Entity>& parent) const -> Result<std::optional<std::size_t>>
{
    if (!parent)
    {
        return std::optional<std::size_t> {};
    }
    auto slot = resolve(*parent);
    if (!slot)
    {
        return std::unexpected {slot.error()};
    }
    return std::optional<std::size_t> {*slot};
}

auto SceneState::localAfterReparent(std::size_t child, std::optional<std::size_t> parent, ReparentMode mode)
    -> Result<std::pair<panda::math::Transform, glm::mat4>>
{
    if (mode == ReparentMode::KeepLocal)
    {
        return std::pair {slotAt(child).local, slotAt(child).localMatrix};
    }
    auto world = getWorldMatrix(makeEntity(child));
    if (!world)
    {
        return std::unexpected {world.error()};
    }
    return preserveWorld(*world, parent);
}

auto SceneState::preserveWorld(const glm::mat4& world, std::optional<std::size_t> parent)
    -> Result<std::pair<panda::math::Transform, glm::mat4>>
{
    if (parent)
    {
        auto updated = updateWorld(*parent);
        if (!updated)
        {
            return std::unexpected {updated.error()};
        }
        auto inverse = checkedInverse(slotAt(*parent).worldMatrix);
        if (!inverse)
        {
            return std::unexpected {inverse.error()};
        }
        return decomposeTransform(*inverse * world);
    }
    return decomposeTransform(world);
}

auto SceneState::wouldCreateCycle(std::size_t child, std::optional<std::size_t> parent) const -> bool
{
    for (auto ancestor = parent; ancestor; ancestor = slotAt(*ancestor).parent)
    {
        if (*ancestor == child)
        {
            return true;
        }
    }
    return false;
}

void SceneState::attach(std::size_t childIndex,
                        std::optional<std::size_t> parentIndex,
                        const panda::math::Transform& local,
                        const glm::mat4& matrix)
{
    auto& child = slotAt(childIndex);
    if (child.parent)
    {
        std::erase(slotAt(*child.parent).children, childIndex);
    }
    child.parent = parentIndex;
    if (parentIndex)
    {
        slotAt(*parentIndex).children.push_back(childIndex);
    }
    child.local = local;
    child.localMatrix = matrix;
}

auto SceneState::updateWorld(std::size_t slotIndex) -> Result<void>
{
    auto pending = std::vector<std::size_t> {};
    for (auto current = std::optional {slotIndex}; current && slotAt(*current).dirty; current = slotAt(*current).parent)
    {
        pending.push_back(*current);
    }
    for (const auto current : std::views::reverse(pending))
    {
        auto& slot = slotAt(current);
        const auto parentWorld = slot.parent ? slotAt(*slot.parent).worldMatrix : glm::mat4 {1.0F};
        const auto world = parentWorld * slot.localMatrix;
        if (!isFinite(world))
        {
            return std::unexpected {makeError(ErrorCode::InvalidArgument, "World transform is not representable")};
        }
        slot.worldMatrix = world;
        slot.dirty = false;
    }
    return {};
}

void SceneState::markDirty(std::size_t slotIndex)
{
    auto pending = std::vector<std::size_t> {slotIndex};
    while (!pending.empty())
    {
        const auto current = pending.back();
        pending.pop_back();
        slotAt(current).dirty = true;
        pending.insert(pending.end(), slotAt(current).children.begin(), slotAt(current).children.end());
    }
}

auto SceneState::getParentWorld(std::optional<std::size_t> parent) -> Result<glm::mat4>
{
    if (!parent)
    {
        return glm::mat4 {1.0F};
    }
    auto updated = updateWorld(*parent);
    if (!updated)
    {
        return std::unexpected {updated.error()};
    }
    return slotAt(*parent).worldMatrix;
}

void SceneState::destroySlot(std::size_t slotIndex)
{
    auto& slot = slotAt(slotIndex);
    if (slot.parent)
    {
        std::erase(slotAt(*slot.parent).children, slotIndex);
    }
    if (slot.objectId)
    {
        const auto objectSlot = _objectSlots.find(*slot.objectId);
        ::panda::expect(objectSlot != _objectSlots.end(), "Scene ObjectId is missing from the object index");
        objectSlot->second.reset();
    }
    if (_activeCamera == slotIndex)
    {
        _activeCamera.reset();
    }
    const auto reuseCount = slot.reuseCount + 1;
    slot = Slot {};
    slot.reuseCount = reuseCount;
    _freeSlots.push_back(slotIndex);
}

auto SceneState::setMesh(const Entity& entity, std::optional<MeshComponent> mesh) -> Result<void>
{
    auto index = resolve(entity);
    if (!index)
    {
        return std::unexpected {index.error()};
    }
    if (mesh &&
        (!mesh->mesh.isValid() || mesh->mesh.getVertexStrideBytes() != panda::geometry::standardMeshVertexStrideBytes ||
         !isFinite(mesh->tint) || glm::any(glm::lessThan(mesh->tint, glm::vec4 {0.0F}))))
    {
        return std::unexpected {makeError(ErrorCode::InvalidArgument, "Scene mesh or tint is invalid")};
    }
    if (mesh && !_materials.contains(mesh->materialId.getValue()))
    {
        return std::unexpected {makeError(ErrorCode::InvalidArgument, "Scene material ID is unknown")};
    }
    slotAt(*index).mesh = std::move(mesh);
    return {};
}

auto SceneState::snapshotObject(ObjectId id, const Slot& slot) const -> SceneSnapshot::Object
{
    auto object = SceneSnapshot::Object {.id = id,
                                         .name = slot.name,
                                         .localTransform = slot.local,
                                         .parentId = slot.parent ? slotAt(*slot.parent).objectId : std::nullopt,
                                         .visible = slot.visible,
                                         .mesh = slot.mesh,
                                         .camera = slot.camera,
                                         .light = slot.light};
    return object;
}

auto SceneState::getObjectSnapshot(const Entity& entity) const -> Result<SceneSnapshot::Object>
{
    const auto index = resolve(entity);
    if (!index)
    {
        return std::unexpected {index.error()};
    }
    const auto& slot = slotAt(*index);
    const auto objectId = ::panda::expect(slot.objectId, "Live Scene entity is missing its ObjectId");
    return snapshotObject(objectId, slot);
}

auto SceneState::getSnapshot() const -> SceneSnapshot
{
    auto snapshot = SceneSnapshot {.documentId = _documentId,
                                   .settings = _settings,
                                   .activeCameraId = _activeCamera ? slotAt(*_activeCamera).objectId : std::nullopt,
                                   .environment = _environment,
                                   .skybox = _skybox,
                                   .materials = {},
                                   .objects = {}};
    snapshot.materials.reserve(_materials.size());
    for (const auto& [id, material] : _materials)
    {
        snapshot.materials.push_back({.id = MaterialId {id}, .material = material});
    }
    snapshot.objects.reserve(_slots.size() - _freeSlots.size());
    for (const auto& [id, index] : _objectSlots)
    {
        if (index)
        {
            snapshot.objects.push_back(snapshotObject(id, slotAt(*index)));
        }
    }
    return snapshot;
}

auto SceneState::setCamera(const Entity& entity, std::optional<panda::rendering::CameraLens> camera) -> Result<void>
{
    auto index = resolve(entity);
    if (!index)
    {
        return std::unexpected {index.error()};
    }
    auto validation = validateCamera(camera);
    if (!validation)
    {
        return std::unexpected {validation.error()};
    }
    slotAt(*index).camera = camera;
    if (!slotAt(*index).camera && _activeCamera == *index)
    {
        _activeCamera.reset();
    }
    return {};
}

auto SceneState::setLight(const Entity& entity, std::optional<panda::scene::Light> light) -> Result<void>
{
    auto index = resolve(entity);
    if (!index)
    {
        return std::unexpected {index.error()};
    }
    if (light && !isValidSceneLight(*light))
    {
        return std::unexpected {makeError(ErrorCode::InvalidArgument, "Scene light is invalid")};
    }
    slotAt(*index).light = light;
    return {};
}

auto SceneState::setEnvironment(std::optional<panda::rendering::EnvironmentLighting> environment) -> Result<void>
{
    if (environment &&
        (!isEnvironmentMap(environment->diffuseIrradiance) || environment->diffuseIrradiance.getMipLevels() != 1 ||
         !isEnvironmentMap(environment->specularRadiance) || environment->specularRadiance.getMipLevels() < 2))
    {
        return std::unexpected {makeError(ErrorCode::InvalidArgument,
                                          "Environment requires sampled RGBA16F cubemaps with one diffuse mip "
                                          "and at least two specular mips")};
    }
    _environment = std::move(environment);
    return {};
}

auto SceneState::setSkybox(std::optional<panda::resources::Texture> skybox) -> Result<void>
{
    if (skybox && (!isEnvironmentMap(*skybox) || skybox->getMipLevels() == 0))
    {
        return std::unexpected {
            makeError(ErrorCode::InvalidArgument, "Skybox requires a sampled RGBA16F cubemap with at least one mip")};
    }
    _skybox = std::move(skybox);
    return {};
}

auto SceneState::setVisible(const Entity& entity, bool visible) -> Result<void>
{
    auto index = resolve(entity);
    if (!index)
    {
        return std::unexpected {index.error()};
    }
    slotAt(*index).visible = visible;
    return {};
}

auto SceneState::setActiveCamera(std::optional<Entity> entity) -> Result<void>
{
    if (!entity)
    {
        _activeCamera.reset();
        return {};
    }
    auto index = resolve(*entity);
    if (!index)
    {
        return std::unexpected {index.error()};
    }
    if (!slotAt(*index).camera)
    {
        return std::unexpected {makeError(ErrorCode::InvalidArgument, "Active object has no camera")};
    }
    _activeCamera = *index;
    return {};
}

auto SceneState::createRenderView(float aspectRatio) -> Result<panda::rendering::RenderView>
{
    return SceneRenderViewBuilder {*this}.build(aspectRatio);
}
}
