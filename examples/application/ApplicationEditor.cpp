#include "ApplicationEditor.hpp"

#include <imgui.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <format>
#include <glm/ext/matrix_float4x4.hpp>
#include <glm/ext/quaternion_float.hpp>
#include <glm/ext/vector_float3.hpp>
#include <glm/ext/vector_float4.hpp>
#include <glm/geometric.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/gtc/type_ptr.hpp>
#include <glm/matrix.hpp>
#include <glm/trigonometric.hpp>
#include <glm/vector_relational.hpp>
#include <map>
#include <numbers>
#include <optional>
#include <panda/Error.hpp>
#include <panda/Overloaded.hpp>
#include <panda/diagnostics/log/Logger.hpp>
#include <panda/import/Import.hpp>
#include <panda/math/Transform.hpp>
#include <panda/rendering/Camera.hpp>
#include <panda/rendering/RenderView.hpp>
#include <panda/scene/Entity.hpp>
#include <panda/scene/ObjectId.hpp>
#include <panda/scene/Scene.hpp>
#include <panda/tools/camera/Navigation.hpp>
#include <panda/tools/debug/Draw.hpp>
#include <string>
#include <string_view>
#include <tuple>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

namespace panda::application
{
using panda::math::Transform;
using panda::rendering::Material;
using panda::rendering::RenderCamera;
using panda::rendering::RenderView;

namespace
{
using Object = scene::SceneSnapshot::Object;
// Light gizmos are schematic indicators, not exact attenuation boundaries.
constexpr auto lightGizmoRangeScale = 0.25F;

void drawMouseBinding(EditorState& state, bool& bindingStarted);
void drawNavigationTuning(EditorState& state);
void captureBinding(EditorState& state, bool bindingStarted);
void captureMouseBinding(EditorState& state);
void captureKeyBinding(EditorState& state);
void drawBindingRow(ImGuiKey key, BindingAction action, EditorState& state, bool& bindingStarted);
auto getBindingName(BindingAction action) -> std::string_view;
void drawDebugButtons(const EditorState& state, EditorActions& actions);
auto makeMarker(const EditorState& state, DebugMarker::Kind kind) -> DebugMarker;
void drawDebugMarkerList(const EditorState& state);
auto getDebugMarkerName(DebugMarker::Kind kind) -> const char*;
void drawWrappedText(const char* text);
auto hasDuplicateBindings(const tools::camera::NavigationBindings& bindings) -> bool;
auto unproject(const glm::mat4& inverse, float x, float y, float z) -> glm::vec3;
auto poseChanged(const Transform& before, const Transform& after) -> bool;
void drawMaterialValues(const scene::SceneSnapshot::RegisteredMaterial& registered, SceneEdits& edits);

auto findObject(const scene::SceneSnapshot& snapshot, scene::ObjectId id) -> const Object*
{
    const auto found = std::ranges::find(snapshot.objects, id, &Object::id);
    return found == snapshot.objects.end() ? nullptr : &*found;
}

auto materialUserCount(const scene::SceneSnapshot& snapshot, scene::MaterialId id) -> std::size_t
{
    return static_cast<std::size_t>(std::ranges::count_if(snapshot.objects, [id](const auto& object) {
        return object.mesh && object.mesh->materialId == id;
    }));
}

using ObjectTree = std::map<std::optional<scene::ObjectId>, std::vector<const Object*>>;

struct OpenObjectNode
{
    const std::vector<const Object*>* children;
    std::size_t nextChild;
};

struct SpotLightGizmo
{
    glm::vec3 position;
    glm::vec3 direction;
    const panda::rendering::SpotLightSettings& light;
    glm::vec4 color;
};

struct MovementBinding
{
    BindingAction action;
    ImGuiKey tools::camera::NavigationBindings::* key;
};

using MovementKeyMember = ImGuiKey tools::camera::NavigationBindings::*;

constexpr auto movementBindings = std::array {
    MovementBinding {.action = BindingAction::Forward,  .key = &tools::camera::NavigationBindings::forward },
    MovementBinding {.action = BindingAction::Backward, .key = &tools::camera::NavigationBindings::backward},
    MovementBinding {.action = BindingAction::Left,     .key = &tools::camera::NavigationBindings::left    },
    MovementBinding {.action = BindingAction::Right,    .key = &tools::camera::NavigationBindings::right   },
    MovementBinding {.action = BindingAction::Up,       .key = &tools::camera::NavigationBindings::up      },
    MovementBinding {.action = BindingAction::Down,     .key = &tools::camera::NavigationBindings::down    }
};

auto buildObjectTree(const scene::SceneSnapshot& snapshot) -> ObjectTree
{
    auto tree = ObjectTree {};
    for (const auto& object : snapshot.objects)
    {
        tree[object.parentId].push_back(&object);
    }
    return tree;
}

auto makeObjectNodeFlags(const Object& object, bool hasChildren, const EditorState& state, bool defaultOpen)
    -> ImGuiTreeNodeFlags
{
    auto flags = static_cast<std::uint32_t>(ImGuiTreeNodeFlags_OpenOnArrow) |
                 static_cast<std::uint32_t>(ImGuiTreeNodeFlags_SpanAvailWidth);
    if (state.selectedObject == object.id)
    {
        flags |= static_cast<std::uint32_t>(ImGuiTreeNodeFlags_Selected);
    }
    if (defaultOpen)
    {
        flags |= static_cast<std::uint32_t>(ImGuiTreeNodeFlags_DefaultOpen);
    }
    if (!hasChildren)
    {
        flags |= static_cast<std::uint32_t>(ImGuiTreeNodeFlags_Leaf) |
                 static_cast<std::uint32_t>(ImGuiTreeNodeFlags_NoTreePushOnOpen);
    }
    return static_cast<ImGuiTreeNodeFlags>(flags);
}

auto drawObjectNode(const Object& object, const ObjectTree& tree, EditorState& state, bool defaultOpen)
    -> const std::vector<const Object*>*
{
    const auto children = tree.find(object.id);
    const auto hasChildren = children != tree.end() && !children->second.empty();
    const auto flags = makeObjectNodeFlags(object, hasChildren, state, defaultOpen);
    const auto name = object.name.empty() ? std::string {"Object"} : object.name;
    const auto label = name + "##" + std::to_string(object.id.getValue());
    const auto open = ImGui::TreeNodeEx(label.c_str(), flags);
    if (ImGui::IsItemClicked())
    {
        state.selectedObject = object.id;
    }
    if (open && hasChildren)
    {
        return &children->second;
    }
    return nullptr;
}

void drawObjectBranch(const Object& root, const ObjectTree& tree, EditorState& state)
{
    auto openNodes = std::vector<OpenObjectNode> {};
    if (const auto* const children = drawObjectNode(root, tree, state, true); children != nullptr)
    {
        openNodes.push_back(OpenObjectNode {.children = children, .nextChild = 0});
    }
    while (!openNodes.empty())
    {
        auto& current = openNodes.back();
        if (current.nextChild == current.children->size())
        {
            ImGui::TreePop();
            openNodes.pop_back();
            continue;
        }
        const auto* const child = current.children->at(current.nextChild++);
        if (const auto* const children = drawObjectNode(*child, tree, state, false); children != nullptr)
        {
            openNodes.push_back(OpenObjectNode {.children = children, .nextChild = 0});
        }
    }
}

void drawObjectTree(const ObjectTree& tree, const std::vector<const Object*>& roots, EditorState& state)
{
    for (const auto* const root : roots)
    {
        drawObjectBranch(*root, tree, state);
    }
}

void drawObjectList(const scene::SceneSnapshot& snapshot, EditorState& state)
{
    const auto tree = buildObjectTree(snapshot);
    const auto roots = tree.find(std::nullopt);
    if (roots == tree.end())
    {
        ImGui::TextUnformatted("The scene is empty.");
        return;
    }
    drawObjectTree(tree, roots->second, state);
}

void drawTransformEditor(const Object& object, SceneEdits& edits)
{
    if (!ImGui::CollapsingHeader("Transform", ImGuiTreeNodeFlags_DefaultOpen))
    {
        return;
    }
    auto transform = object.localTransform;
    auto changed = ImGui::DragFloat3("Position", glm::value_ptr(transform.position), 0.01F);
    auto angles = glm::degrees(glm::eulerAngles(transform.rotation));
    if (ImGui::DragFloat3("Rotation", glm::value_ptr(angles), 0.25F))
    {
        transform.rotation = glm::quat {glm::radians(angles)};
        changed = true;
    }
    changed = ImGui::DragFloat3("Scale", glm::value_ptr(transform.scale), 0.01F) || changed;
    if (changed)
    {
        edits.transform = std::pair {object.id, transform};
    }
    auto visible = object.visible;
    if (ImGui::Checkbox("Visible", &visible) && visible != object.visible)
    {
        edits.visible = std::pair {object.id, visible};
    }
}

void drawPerspectiveCamera(const Object& object, SceneEdits& edits)
{
    if (!object.camera)
    {
        return;
    }
    const auto* const source = std::get_if<panda::rendering::PerspectiveLens>(&*object.camera);
    if (source == nullptr)
    {
        return;
    }
    auto camera = *source;
    auto fieldOfView = glm::degrees(camera.verticalFieldOfViewRadians);
    auto changed = ImGui::DragFloat("Field of view", &fieldOfView, 0.25F, 1.0F, 179.0F, "%.1f deg");
    if (changed)
    {
        camera.verticalFieldOfViewRadians = glm::radians(fieldOfView);
    }
    changed = ImGui::DragFloat("Near plane", &camera.nearPlane, 0.01F, 0.001F, 1000.0F) || changed;
    changed = ImGui::DragFloat("Far plane", &camera.farPlane, 1.0F, 0.01F, 100000.0F) || changed;
    if (changed)
    {
        edits.camera = std::pair {object.id, panda::rendering::CameraLens {camera}};
    }
}

void drawOrthographicCamera(const Object& object, SceneEdits& edits)
{
    if (!object.camera)
    {
        return;
    }
    const auto* const source = std::get_if<panda::rendering::OrthographicLens>(&*object.camera);
    if (source == nullptr)
    {
        return;
    }
    auto camera = *source;
    auto changed = ImGui::DragFloat("Height", &camera.height, 0.05F, 0.001F, 100000.0F);
    changed = ImGui::DragFloat("Near plane", &camera.nearPlane, 0.01F, 0.001F, 1000.0F) || changed;
    changed = ImGui::DragFloat("Far plane", &camera.farPlane, 1.0F, 0.01F, 100000.0F) || changed;
    if (changed)
    {
        edits.camera = std::pair {object.id, panda::rendering::CameraLens {camera}};
    }
}

void drawCameraLensEditor(const Object& object, SceneEdits& edits)
{
    if (!object.camera)
    {
        if (ImGui::Button("Add perspective camera"))
        {
            edits.camera = std::pair {object.id, panda::rendering::CameraLens {panda::rendering::PerspectiveLens {}}};
        }
        return;
    }
    if (std::holds_alternative<panda::rendering::PerspectiveLens>(*object.camera))
    {
        drawPerspectiveCamera(object, edits);
        return;
    }
    drawOrthographicCamera(object, edits);
}

void drawCameraSelection(const scene::SceneSnapshot& snapshot, const Object& object, SceneEdits& edits)
{
    if (snapshot.activeCameraId == object.id)
    {
        ImGui::TextUnformatted("Active render camera");
    }
    else if (object.camera && ImGui::Button("Use as active camera"))
    {
        edits.activeCamera = object.id;
    }
}

void drawCameraEditor(const scene::SceneSnapshot& snapshot, const Object& object, SceneEdits& edits)
{
    if (!ImGui::CollapsingHeader("Camera"))
    {
        return;
    }
    drawCameraLensEditor(object, edits);
    drawCameraSelection(snapshot, object, edits);
}

template <typename LightType>
auto editLightValues(LightType& value) -> bool
{
    auto changed = ImGui::ColorEdit3("Color", glm::value_ptr(value.color));
    changed = ImGui::DragFloat("Intensity", &value.intensity, 0.1F, 0.0F, 10000.0F) || changed;
    if constexpr (!std::is_same_v<LightType, panda::rendering::DirectionalLightSettings>)
    {
        changed = ImGui::DragFloat("Range", &value.rangeMeters, 0.05F, 0.001F, 100000.0F) || changed;
    }
    if constexpr (std::is_same_v<LightType, panda::rendering::SpotLightSettings>)
    {
        auto angle = glm::degrees(value.outerConeAngleRadians);
        if (ImGui::DragFloat("Outer cone", &angle, 0.25F, 0.1F, 90.0F, "%.1f deg"))
        {
            value.outerConeAngleRadians = glm::radians(angle);
            changed = true;
        }
    }
    return changed;
}

auto editLight(scene::Light& light) -> bool
{
    return std::visit(
        [](auto& value) {
            return editLightValues(value);
        },
        light);
}

void drawLightEditor(const Object& object, SceneEdits& edits)
{
    if (!ImGui::CollapsingHeader("Light"))
    {
        return;
    }
    if (!object.light)
    {
        ImGui::TextUnformatted("Add lights from the Lights panel.");
        return;
    }
    auto light = *object.light;
    if (editLight(light))
    {
        edits.light = std::pair {object.id, light};
    }
}

void drawMaterialEditor(const scene::SceneSnapshot& snapshot, const Object& object, SceneEdits& edits)
{
    if (!object.mesh || !ImGui::CollapsingHeader("Material"))
    {
        return;
    }
    const auto registered =
        std::ranges::find(snapshot.materials, object.mesh->materialId, &scene::SceneSnapshot::RegisteredMaterial::id);
    if (registered == snapshot.materials.end())
    {
        ImGui::TextUnformatted("Material entry is missing.");
        return;
    }
    const auto users = materialUserCount(snapshot, registered->id);
    const auto userText = std::format("Shared by {} object(s)", users);
    ImGui::TextUnformatted(userText.c_str());
    if (users > 1 && ImGui::Button("Make unique for this object"))
    {
        edits.makeMaterialUnique = object.id;
        return;
    }
    drawMaterialValues(*registered, edits);
}

void drawMaterialValues(const scene::SceneSnapshot::RegisteredMaterial& registered, SceneEdits& edits)
{
    auto material = registered.material;
    auto changed = ImGui::ColorEdit4("Base color", glm::value_ptr(material.baseColor));
    changed = ImGui::ColorEdit3("Emissive", glm::value_ptr(material.emissive)) || changed;
    changed = ImGui::SliderFloat("Metallic", &material.metallic, 0.0F, 1.0F) || changed;
    changed = ImGui::SliderFloat("Roughness", &material.roughness, 0.0F, 1.0F) || changed;
    if (changed)
    {
        edits.material = std::pair {registered.id, std::move(material)};
    }
}

void drawScenePanel(const scene::SceneSnapshot& snapshot, EditorState& state)
{
    if (state.selectedObject && findObject(snapshot, *state.selectedObject) == nullptr)
    {
        state.selectedObject.reset();
    }
    if (ImGui::CollapsingHeader("Scene", ImGuiTreeNodeFlags_DefaultOpen))
    {
        drawObjectList(snapshot, state);
    }
}

void drawSelectedObjectDetails(const scene::SceneSnapshot& snapshot, const Object& object, SceneEdits& edits)
{
    const auto name = object.name.empty() ? std::string {"Object"} : object.name;
    const auto objectText = std::format("{} ({})", name, object.id.getValue());
    ImGui::TextUnformatted(objectText.c_str());
    drawTransformEditor(object, edits);
    drawCameraEditor(snapshot, object, edits);
    drawLightEditor(object, edits);
    drawMaterialEditor(snapshot, object, edits);
}

void drawInspector(const scene::SceneSnapshot& snapshot, const EditorState& state, SceneEdits& edits)
{
    if (!ImGui::CollapsingHeader("Inspector", ImGuiTreeNodeFlags_DefaultOpen))
    {
        return;
    }
    if (!state.error.empty())
    {
        ImGui::PushTextWrapPos();
        ImGui::TextUnformatted(state.error.c_str());
        ImGui::PopTextWrapPos();
    }
    const auto* const object = state.selectedObject ? findObject(snapshot, *state.selectedObject) : nullptr;
    if (object == nullptr)
    {
        ImGui::TextUnformatted("Select an object in the Scene panel.");
    }
    else
    {
        drawSelectedObjectDetails(snapshot, *object, edits);
    }
}

template <typename Iterator>
auto movementKey(Iterator iterator) -> std::optional<MovementKeyMember>
{
    if (iterator == movementBindings.end())
    {
        return std::nullopt;
    }
    return iterator->key;
}

auto findMovementKey(BindingAction action) -> std::optional<MovementKeyMember>
{
    return movementKey(std::ranges::find_if(movementBindings, [action](const auto& binding) {
        return binding.action == action;
    }));
}

auto assignMovementKey(tools::camera::NavigationBindings& bindings, BindingAction action, ImGuiKey key) -> bool
{
    const auto member = findMovementKey(action);
    if (!member)
    {
        return false;
    }
    bindings.*(*member) = key;
    return true;
}

auto setCameraBinding(EditorState& state, BindingAction action, ImGuiKey key) -> bool
{
    auto candidate = state.cameraBindings;
    if (!assignMovementKey(candidate, action, key) || hasDuplicateBindings(candidate))
    {
        state.error = "Each camera movement needs a different key.";
        return false;
    }
    state.cameraBindings = candidate;
    state.bindingCapture.reset();
    state.error.clear();
    return true;
}

auto hasDuplicateBindings(const tools::camera::NavigationBindings& bindings) -> bool
{
    auto keys =
        std::array {bindings.forward, bindings.backward, bindings.left, bindings.right, bindings.up, bindings.down};
    std::ranges::sort(keys);
    return std::ranges::adjacent_find(keys) != keys.end();
}

auto getBindingName(BindingAction action) -> std::string_view
{
    static constexpr auto names =
        std::array<std::string_view, 7> {"Forward", "Backward", "Left", "Right", "Up", "Down", "Look"};
    return names.at(static_cast<std::size_t>(action));
}

void drawCameraControls(EditorState& state)
{
    if (!ImGui::CollapsingHeader("Camera controls"))
    {
        return;
    }
    auto bindingStarted = false;
    drawBindingRow(state.cameraBindings.forward, BindingAction::Forward, state, bindingStarted);
    drawBindingRow(state.cameraBindings.backward, BindingAction::Backward, state, bindingStarted);
    drawBindingRow(state.cameraBindings.left, BindingAction::Left, state, bindingStarted);
    drawBindingRow(state.cameraBindings.right, BindingAction::Right, state, bindingStarted);
    drawBindingRow(state.cameraBindings.up, BindingAction::Up, state, bindingStarted);
    drawBindingRow(state.cameraBindings.down, BindingAction::Down, state, bindingStarted);
    drawMouseBinding(state, bindingStarted);
    drawNavigationTuning(state);
    captureBinding(state, bindingStarted);
}

void drawBindingRow(ImGuiKey key, BindingAction action, EditorState& state, bool& bindingStarted)
{
    ImGui::PushID(static_cast<int>(action));
    const auto bindingLabel = std::format("{}: {}", getBindingName(action), ImGui::GetKeyName(key));
    ImGui::TextUnformatted(bindingLabel.c_str());
    ImGui::SameLine();
    if (ImGui::SmallButton("Bind"))
    {
        state.bindingCapture = action;
        bindingStarted = true;
    }
    ImGui::PopID();
}

void drawMouseBinding(EditorState& state, bool& bindingStarted)
{
    const auto mouseLabel = std::format("Look mouse button: {}", static_cast<int>(state.cameraBindings.lookButton));
    ImGui::TextUnformatted(mouseLabel.c_str());
    ImGui::SameLine();
    if (ImGui::SmallButton("Bind mouse"))
    {
        state.bindingCapture = BindingAction::Look;
        bindingStarted = true;
    }
}

void drawNavigationTuning(EditorState& state)
{
    ImGui::DragFloat("Speed (m/s)", &state.cameraBindings.speedMetersPerSecond, 0.1F, 0.1F, 100.0F);
    ImGui::DragFloat("Look sensitivity", &state.cameraBindings.lookRadiansPerPixel, 0.0001F, 0.0001F, 0.05F);
    ImGui::Checkbox("Invert mouse Y", &state.cameraBindings.invertMouseY);
}

void captureBinding(EditorState& state, bool bindingStarted)
{
    if (!state.bindingCapture)
    {
        return;
    }
    ImGui::TextUnformatted("Press a key or mouse button...");
    if (bindingStarted)
    {
        return;
    }
    if (*state.bindingCapture == BindingAction::Look)
    {
        captureMouseBinding(state);
        return;
    }
    captureKeyBinding(state);
}

void captureMouseBinding(EditorState& state)
{
    for (auto button = 0; button < ImGuiMouseButton_COUNT; ++button)
    {
        if (ImGui::IsMouseClicked(button))
        {
            state.cameraBindings.lookButton = static_cast<ImGuiMouseButton>(button);
            state.bindingCapture.reset();
            break;
        }
    }
}

void captureKeyBinding(EditorState& state)
{
    if (!state.bindingCapture)
    {
        return;
    }
    for (auto key = static_cast<int>(ImGuiKey_NamedKey_BEGIN); key < static_cast<int>(ImGuiKey_NamedKey_END); ++key)
    {
        const auto pressed = static_cast<ImGuiKey>(key);
        if (ImGui::IsKeyPressed(pressed, false))
        {
            std::ignore = setCameraBinding(state, *state.bindingCapture, pressed);
            break;
        }
    }
}

void drawWrappedText(const char* text)
{
    ImGui::PushTextWrapPos(0.0F);
    ImGui::TextUnformatted(text);
    ImGui::PopTextWrapPos();
}

void drawModelsPanel(EditorState& state, EditorActions& actions)
{
    if (!ImGui::CollapsingHeader("Models"))
    {
        return;
    }
    ImGui::InputText("Relative model path", state.modelPath.data(), state.modelPath.size());
    if (ImGui::Button("Add model") && state.modelPath.front() != '\0')
    {
        actions.importPath = std::string {state.modelPath.data()};
    }
    drawWrappedText("Path is relative to the application working directory.");
}

void drawLightsPanel(EditorState& state, EditorActions& actions)
{
    if (!ImGui::CollapsingHeader("Lights"))
    {
        return;
    }
    ImGui::DragFloat3("Position", glm::value_ptr(state.lightPosition), 0.05F);
    if (ImGui::Button("Add point light"))
    {
        actions.lights.push_back(LightCreation {
            .light =
                panda::rendering::PointLightSettings {.intensity = 5.0F, .rangeMeters = 5.0F, .shadow = std::nullopt},
            .position = state.lightPosition
        });
    }
    if (ImGui::Button("Add spot light"))
    {
        actions.lights.push_back(LightCreation {
            .light = panda::rendering::SpotLightSettings {.intensity = 8.0F,
                                                          .rangeMeters = 8.0F,
                                                          .innerConeAngleRadians = glm::radians(20.0F),
                                                          .outerConeAngleRadians = glm::radians(35.0F),
                                                          .shadow = std::nullopt},
            .position = state.lightPosition
        });
    }
    if (ImGui::Button("Add directional light"))
    {
        actions.lights.push_back(
            LightCreation {.light = panda::rendering::DirectionalLightSettings {}, .position = state.lightPosition});
    }
}

void drawDebugPanel(EditorState& state, EditorActions& actions)
{
    if (!ImGui::CollapsingHeader("Debug visuals"))
    {
        return;
    }
    ImGui::Checkbox("Show light gizmos", &state.showLightGizmos);
    ImGui::Checkbox("Show active camera frustum", &state.showCameraFrustum);
    ImGui::DragFloat3("Position", glm::value_ptr(state.debugPosition), 0.05F);
    ImGui::DragFloat3("Vector", glm::value_ptr(state.debugVector), 0.05F);
    ImGui::DragFloat("Size", &state.debugSize, 0.05F, 0.01F, 1000.0F);
    ImGui::InputText("Label", state.debugLabel.data(), state.debugLabel.size());
    drawDebugButtons(state, actions);
    const auto markerCount = std::format("Persistent markers: {}", state.debugMarkers.size());
    ImGui::TextUnformatted(markerCount.c_str());
    drawDebugMarkerList(state);
    actions.clearDebugMarkers = ImGui::Button("Clear markers");
}

void drawDebugMarkerList(const EditorState& state)
{
    for (auto index = std::size_t {}; index < state.debugMarkers.size(); ++index)
    {
        const auto& marker = state.debugMarkers.at(index);
        const auto description = std::format("{}. {} at ({:.2f}, {:.2f}, {:.2f})",
                                             index + 1,
                                             getDebugMarkerName(marker.kind),
                                             marker.position.x,
                                             marker.position.y,
                                             marker.position.z);
        ImGui::Bullet();
        ImGui::SameLine();
        drawWrappedText(description.c_str());
        if (marker.kind == DebugMarker::Kind::Label)
        {
            const auto markerName = std::format("   {}", marker.label);
            drawWrappedText(markerName.c_str());
        }
    }
}

auto getDebugMarkerName(DebugMarker::Kind kind) -> const char*
{
    switch (kind)
    {
    case DebugMarker::Kind::Point:
        return "Point";
    case DebugMarker::Kind::Sphere:
        return "Sphere";
    case DebugMarker::Kind::Vector:
        return "Vector";
    case DebugMarker::Kind::Label:
        return "Label";
    }
    return "Unknown";
}

void drawDebugButtons(const EditorState& state, EditorActions& actions)
{
    if (ImGui::Button("Add point"))
    {
        actions.debugMarkers.push_back(makeMarker(state, DebugMarker::Kind::Point));
    }
    if (ImGui::Button("Add sphere"))
    {
        actions.debugMarkers.push_back(makeMarker(state, DebugMarker::Kind::Sphere));
    }
    if (ImGui::Button("Add vector"))
    {
        actions.debugMarkers.push_back(makeMarker(state, DebugMarker::Kind::Vector));
    }
    if (ImGui::Button("Add label"))
    {
        actions.debugMarkers.push_back(makeMarker(state, DebugMarker::Kind::Label));
    }
}

auto makeMarker(const EditorState& state, DebugMarker::Kind kind) -> DebugMarker
{
    return {.kind = kind,
            .position = state.debugPosition,
            .vector = state.debugVector,
            .size = state.debugSize,
            .label = state.debugLabel.data()};
}

void drawApplicationSettings(EditorState& state, EditorActions& actions)
{
    if (ImGui::CollapsingHeader("Application settings", ImGuiTreeNodeFlags_DefaultOpen))
    {
        ImGui::TextUnformatted("Ambient fill (staged)");
        ImGui::DragFloat("Intensity", &state.stagedSettings.ambientIntensity, 0.01F, 0.0F, 2.0F);
        ImGui::TextUnformatted("Environment lighting (staged)");
        ImGui::DragFloat("Environment intensity",
                         &state.stagedSettings.environmentIntensity,
                         0.01F,
                         0.0F,
                         10.0F,
                         "%.2f",
                         ImGuiSliderFlags_AlwaysClamp);
        ImGui::Checkbox("Screen-space AO", &state.stagedSettings.screenSpaceOcclusionEnabled);
        actions.applySettings = ImGui::Button("Apply");
        ImGui::SameLine();
        actions.resetSettings = ImGui::Button("Reset");
    }
}

void drawSceneEditorSections(const scene::SceneSnapshot& snapshot, EditorState& state, EditorActions& actions)
{
    ImGui::PushID("Scene");
    drawScenePanel(snapshot, state);
    ImGui::PopID();

    ImGui::PushID("Inspector");
    drawInspector(snapshot, state, actions.scene);
    ImGui::PopID();

    ImGui::PushID("Application settings");
    drawApplicationSettings(state, actions);
    ImGui::PopID();
}

void drawOtherEditorSections(EditorState& state, EditorActions& actions)
{
    ImGui::PushID("Camera controls");
    drawCameraControls(state);
    ImGui::PopID();

    ImGui::PushID("Models");
    drawModelsPanel(state, actions);
    ImGui::PopID();

    ImGui::PushID("Lights");
    drawLightsPanel(state, actions);
    ImGui::PopID();

    ImGui::PushID("Debug visuals");
    drawDebugPanel(state, actions);
    ImGui::PopID();
}

void drawEditorPanel(const scene::SceneSnapshot& snapshot, EditorState& state, EditorActions& actions)
{
    const auto displaySize = ImGui::GetIO().DisplaySize;
    const auto width = std::min(displaySize.x, std::clamp(displaySize.x * 0.4F, 400.0F, 560.0F));
    ImGui::SetNextWindowPos({displaySize.x - width, 0.0F}, ImGuiCond_Always);
    ImGui::SetNextWindowSize({width, displaySize.y}, ImGuiCond_Always);

    constexpr auto flags = static_cast<ImGuiWindowFlags>(static_cast<unsigned int>(ImGuiWindowFlags_NoMove) |
                                                         static_cast<unsigned int>(ImGuiWindowFlags_NoResize));
    const auto expanded = ImGui::Begin("Editor", nullptr, flags);
    if (expanded)
    {
        // Keep reused widget labels distinct now that the sections share one window.
        drawSceneEditorSections(snapshot, state, actions);
        drawOtherEditorSections(state, actions);
    }
    ImGui::End();
    if (!expanded)
    {
        state.bindingCapture.reset();
    }
}

void drawFrameRateOverlay()
{
    ImGui::SetNextWindowPos({12.0F, 12.0F}, ImGuiCond_Always);
    ImGui::SetNextWindowBgAlpha(0.7F);
    constexpr auto flags = static_cast<ImGuiWindowFlags>(static_cast<unsigned int>(ImGuiWindowFlags_NoDecoration) |
                                                         static_cast<unsigned int>(ImGuiWindowFlags_AlwaysAutoResize) |
                                                         static_cast<unsigned int>(ImGuiWindowFlags_NoInputs) |
                                                         static_cast<unsigned int>(ImGuiWindowFlags_NoSavedSettings));
    if (ImGui::Begin("Frame rate", nullptr, flags))
    {
        const auto frameRate = std::format("{:.1f} FPS", ImGui::GetIO().Framerate);
        ImGui::TextUnformatted(frameRate.c_str());
    }
    ImGui::End();
}

auto hasSceneEdits(const SceneEdits& edits) -> bool
{
    return edits.transform || edits.camera || edits.light || edits.visible || edits.material ||
           edits.makeMaterialUnique || edits.activeCamera;
}

auto resolveEntity(const scene::Scene& scene, scene::ObjectId id) -> Result<scene::Entity>
{
    const auto entity = scene.findEntity(id);
    if (!entity)
    {
        return std::unexpected {makeError(ErrorCode::InvalidArgument, "The selected scene object no longer exists")};
    }
    return *entity;
}

auto applyTransform(scene::Scene& scene, const std::optional<std::pair<scene::ObjectId, Transform>>& edit)
    -> Result<void>
{
    if (!edit)
    {
        return {};
    }
    auto entity = resolveEntity(scene, edit->first);
    return entity ? scene.setLocalTransform(*entity, edit->second) : Result<void> {std::unexpected {entity.error()}};
}

auto applyCamera(scene::Scene& scene,
                 const std::optional<std::pair<scene::ObjectId, panda::rendering::CameraLens>>& edit) -> Result<void>
{
    if (!edit)
    {
        return {};
    }
    auto entity = resolveEntity(scene, edit->first);
    if (!entity)
    {
        return std::unexpected {entity.error()};
    }
    return scene.setCamera(*entity, edit->second);
}

auto applyLight(scene::Scene& scene, const std::optional<std::pair<scene::ObjectId, scene::Light>>& edit)
    -> Result<void>
{
    if (!edit)
    {
        return {};
    }
    auto entity = resolveEntity(scene, edit->first);
    return entity ? scene.setLight(*entity, edit->second) : Result<void> {std::unexpected {entity.error()}};
}

auto applyVisibility(scene::Scene& scene, const std::optional<std::pair<scene::ObjectId, bool>>& edit) -> Result<void>
{
    if (!edit)
    {
        return {};
    }
    auto entity = resolveEntity(scene, edit->first);
    return entity ? scene.setVisible(*entity, edit->second) : Result<void> {std::unexpected {entity.error()}};
}

auto applyMaterial(scene::Scene& scene, const std::optional<std::pair<scene::MaterialId, Material>>& edit)
    -> Result<void>
{
    return edit ? scene.setMaterial(edit->first, edit->second) : Result<void> {};
}

auto makeMaterialUnique(scene::Scene& scene, const std::optional<scene::ObjectId>& edit) -> Result<void>
{
    if (!edit)
    {
        return {};
    }
    auto entity = resolveEntity(scene, *edit);
    if (!entity)
    {
        return std::unexpected {entity.error()};
    }
    const auto material = scene.cloneAndAssignMaterial(*entity);
    return material ? Result<void> {} : Result<void> {std::unexpected {material.error()}};
}

auto setActiveCamera(scene::Scene& scene, const std::optional<scene::ObjectId>& edit) -> Result<void>
{
    if (!edit)
    {
        return {};
    }
    auto entity = resolveEntity(scene, *edit);
    return entity ? scene.setActiveCamera(*entity) : Result<void> {std::unexpected {entity.error()}};
}

auto applySpatialSceneEdits(scene::Scene& scene, const SceneEdits& edits) -> Result<void>
{
    if (auto result = applyTransform(scene, edits.transform); !result)
    {
        return result;
    }
    if (auto result = applyCamera(scene, edits.camera); !result)
    {
        return result;
    }
    return applyLight(scene, edits.light);
}

auto applyMaterialSceneEdits(scene::Scene& scene, const SceneEdits& edits) -> Result<void>
{
    if (auto result = applyVisibility(scene, edits.visible); !result)
    {
        return result;
    }
    if (auto result = applyMaterial(scene, edits.material); !result)
    {
        return result;
    }
    return makeMaterialUnique(scene, edits.makeMaterialUnique);
}

auto applySceneEdits(scene::Scene& scene, const SceneEdits& edits) -> Result<void>
{
    if (auto result = applySpatialSceneEdits(scene, edits); !result)
    {
        return result;
    }
    if (auto result = applyMaterialSceneEdits(scene, edits); !result)
    {
        return result;
    }
    return setActiveCamera(scene, edits.activeCamera);
}

auto createLight(scene::Scene& scene, const LightCreation& creation) -> Result<void>
{
    const auto name = std::visit(panda::detail::Overloaded {[](const panda::rendering::DirectionalLightSettings&) {
                                                                return std::string {"Directional light"};
                                                            },
                                                            [](const panda::rendering::PointLightSettings&) {
                                                                return std::string {"Point light"};
                                                            },
                                                            [](const panda::rendering::SpotLightSettings&) {
                                                                return std::string {"Spot light"};
                                                            }},
                                 creation.light);
    auto entity = scene.createEntity({.name = name, .localTransform = {.position = creation.position}});
    if (!entity)
    {
        return std::unexpected {entity.error()};
    }
    return scene.setLight(*entity, creation.light);
}

void reportEditorImportWarnings(const import::ImportedAsset& asset)
{
    for (const auto& warning : asset.getWarnings())
    {
        panda::log::warning("Model import: {}",
                            warning.selector.empty() ? warning.message : warning.selector + ": " + warning.message);
    }
}

auto importModel(scene::Scene& scene, const Engine& engine, const std::string& path) -> Result<void>
{
    auto asset = import::loadModel(engine, std::filesystem::current_path(), path);
    if (!asset)
    {
        return std::unexpected {asset.error()};
    }
    reportEditorImportWarnings(*asset);
    const auto instance = asset->instantiate(scene);
    return instance ? Result<void> {} : Result<void> {std::unexpected {instance.error()}};
}

auto applyContentActions(scene::Scene& scene, const Engine& engine, const EditorActions& actions) -> Result<void>
{
    for (const auto& light : actions.lights)
    {
        if (auto result = createLight(scene, light); !result)
        {
            return result;
        }
    }
    return actions.importPath ? importModel(scene, engine, *actions.importPath) : Result<void> {};
}

void applyDebugActions(EditorState& state, const EditorActions& actions)
{
    if (actions.clearDebugMarkers)
    {
        state.debugMarkers.clear();
    }
    state.debugMarkers.insert(state.debugMarkers.end(), actions.debugMarkers.begin(), actions.debugMarkers.end());
}

auto hasChanges(const EditorActions& actions) -> bool
{
    return hasSceneEdits(actions.scene) || !actions.lights.empty() || actions.importPath ||
           !actions.debugMarkers.empty() || actions.clearDebugMarkers || actions.applySettings || actions.resetSettings;
}

auto applySettings(scene::Scene& scene, EditorState& state, const EditorActions& actions) -> Result<void>
{
    if (actions.resetSettings)
    {
        state.stagedSettings = state.appliedSettings;
        return {};
    }
    if (!actions.applySettings)
    {
        return {};
    }
    if (auto result = scene.setSettings(state.stagedSettings); !result)
    {
        return result;
    }
    state.appliedSettings = scene.getSettings();
    return {};
}

auto updateCameraPose(scene::Scene& scene, const EditorState& state, float deltaSeconds) -> Result<void>
{
    const auto snapshot = scene.getSnapshot();
    if (!snapshot.activeCameraId)
    {
        return {};
    }
    const auto entity = scene.findEntity(*snapshot.activeCameraId);
    if (!entity)
    {
        return {};
    }
    const auto pose = scene.getLocalTransform(*entity);
    if (!pose)
    {
        return std::unexpected {pose.error()};
    }
    auto moved = tools::camera::navigate(*pose, state.cameraBindings, deltaSeconds);
    if (!moved)
    {
        return std::unexpected {moved.error()};
    }
    return poseChanged(*pose, *moved) ? scene.setLocalTransform(*entity, *moved) : Result<void> {};
}

auto poseChanged(const Transform& before, const Transform& after) -> bool
{
    return glm::any(glm::notEqual(before.position, after.position)) ||
           glm::any(
               glm::notEqual(glm::vec4 {before.rotation.x, before.rotation.y, before.rotation.z, before.rotation.w},
                             glm::vec4 {after.rotation.x, after.rotation.y, after.rotation.z, after.rotation.w}));
}

void drawDirectionalLight(glm::vec3 position, glm::vec3 direction, glm::vec4 color, tools::debug::Draw& draw)
{
    static constexpr auto arrowLengthMeters = 1.5F;
    static constexpr auto arrowHeadLengthMeters = 0.12F;
    static constexpr auto arrowHeadHalfWidthMeters = 0.06F;
    static constexpr auto arrowOffsets = std::array {-0.3F, 0.0F, 0.3F};
    const auto style = tools::debug::LineStyle {.color = color};
    const auto referenceAxis =
        std::abs(direction.y) < 0.99F ? glm::vec3 {0.0F, 1.0F, 0.0F} : glm::vec3 {1.0F, 0.0F, 0.0F};
    const auto right = glm::normalize(glm::cross(direction, referenceAxis));
    for (const auto offset : arrowOffsets)
    {
        const auto start = position + right * offset;
        const auto tip = start + direction * arrowLengthMeters;
        const auto headBase = tip - direction * arrowHeadLengthMeters;
        draw.line(start, tip, style);
        draw.line(tip, headBase + right * arrowHeadHalfWidthMeters, style);
        draw.line(tip, headBase - right * arrowHeadHalfWidthMeters, style);
    }
}

void drawSpotLight(const SpotLightGizmo& gizmo, tools::debug::Draw& draw)
{
    static constexpr auto coneSegments = std::size_t {16};
    const auto referenceAxis =
        std::abs(gizmo.direction.y) < 0.99F ? glm::vec3 {0.0F, 1.0F, 0.0F} : glm::vec3 {1.0F, 0.0F, 0.0F};
    const auto style = tools::debug::LineStyle {.color = gizmo.color};
    const auto right = glm::normalize(glm::cross(gizmo.direction, referenceAxis));
    const auto up = glm::normalize(glm::cross(right, gizmo.direction));
    const auto gizmoRange = gizmo.light.rangeMeters * lightGizmoRangeScale;
    const auto base = gizmo.position + gizmo.direction * gizmoRange;
    const auto radius = gizmoRange * std::tan(gizmo.light.outerConeAngleRadians);
    auto previous = base + right * radius;
    for (auto segment = std::size_t {}; segment < coneSegments; ++segment)
    {
        const auto angle =
            2.0F * std::numbers::pi_v<float> * static_cast<float>(segment + 1) / static_cast<float>(coneSegments);
        const auto next = base + radius * std::cos(angle) * right + std::sin(angle) * up;
        draw.line(previous, next, style);
        previous = next;
    }
    draw.line(gizmo.position, base + right * radius, style);
    draw.line(gizmo.position, base - right * radius, style);
}

void addLightVisual(const Object& object, const glm::mat4& world, tools::debug::Draw& draw)
{
    if (!object.light)
    {
        return;
    }
    const auto position = glm::vec3 {world[3]};
    const auto direction = glm::normalize(-glm::vec3 {world[2]});
    std::visit(
        panda::detail::Overloaded {
            [&](const panda::rendering::DirectionalLightSettings& light) {
                const auto color = glm::vec4 {light.color, 1.0F};
                drawDirectionalLight(position, direction, color, draw);
            },
            [&](const panda::rendering::PointLightSettings& light) {
                const auto color = glm::vec4 {light.color, 1.0F};
                draw.point(position, {.color = color});
                draw.wireSphere(position, light.rangeMeters * lightGizmoRangeScale, {.color = color});
            },
            [&](const panda::rendering::SpotLightSettings& light) {
                const auto color = glm::vec4 {light.color, 1.0F};
                drawSpotLight(
                    SpotLightGizmo {.position = position, .direction = direction, .light = light, .color = color},
                    draw);
            },
        },
        *object.light);
}

auto appendLightVisuals(scene::Scene& scene, const scene::SceneSnapshot& snapshot, tools::debug::Draw& draw)
    -> Result<void>
{
    for (const auto& object : snapshot.objects)
    {
        if (!object.light || !object.visible)
        {
            continue;
        }
        const auto entity = scene.findEntity(object.id);
        if (!entity)
        {
            continue;
        }
        const auto world = scene.getWorldMatrix(*entity);
        if (!world)
        {
            return std::unexpected {world.error()};
        }
        addLightVisual(object, *world, draw);
    }
    return {};
}

void addCameraFrustum(const RenderCamera& camera, tools::debug::Draw& draw)
{
    const auto inverse = glm::inverse(camera.viewProjection);
    const auto corners = std::array {unproject(inverse, -1.0F, -1.0F, 0.02F),
                                     unproject(inverse, 1.0F, -1.0F, 0.02F),
                                     unproject(inverse, 1.0F, 1.0F, 0.02F),
                                     unproject(inverse, -1.0F, 1.0F, 0.02F),
                                     unproject(inverse, -1.0F, -1.0F, 0.99F),
                                     unproject(inverse, 1.0F, -1.0F, 0.99F),
                                     unproject(inverse, 1.0F, 1.0F, 0.99F),
                                     unproject(inverse, -1.0F, 1.0F, 0.99F)};
    const auto color = glm::vec4 {0.25F, 0.85F, 1.0F, 1.0F};
    const auto style = tools::debug::LineStyle {.color = color};
    for (auto corner = std::size_t {}; corner < 4; ++corner)
    {
        draw.line(corners.at(corner), corners.at((corner + 1) % 4), style);
        draw.line(corners.at(corner + 4), corners.at(((corner + 1) % 4) + 4), style);
        draw.line(corners.at(corner), corners.at(corner + 4), style);
    }
}

auto unproject(const glm::mat4& inverse, float x, float y, float z) -> glm::vec3
{
    const auto point = inverse * glm::vec4 {x, y, z, 1.0F};
    return glm::vec3 {point} / point.w;
}

void addDebugMarker(const DebugMarker& marker, tools::debug::Draw& draw)
{
    switch (marker.kind)
    {
    case DebugMarker::Kind::Point:
        draw.point(marker.position, {.color = marker.color, .sizeMeters = marker.size});
        break;
    case DebugMarker::Kind::Sphere:
        draw.wireSphere(marker.position, marker.size, {.color = marker.color});
        break;
    case DebugMarker::Kind::Vector:
        draw.arrow(marker.position, marker.vector * marker.size, {.color = marker.color});
        break;
    case DebugMarker::Kind::Label:
        draw.label(marker.position, marker.label, {.color = marker.color, .heightMeters = marker.size});
        break;
    }
}

void addDebugMarkers(const EditorState& state, tools::debug::Draw& draw)
{
    for (const auto& marker : state.debugMarkers)
    {
        addDebugMarker(marker, draw);
    }
}

}

auto drawApplicationEditor(const scene::SceneSnapshot& snapshot, EditorState& state) -> EditorActions
{
    auto actions = EditorActions {};
    drawFrameRateOverlay();
    drawEditorPanel(snapshot, state, actions);
    return actions;
}

auto applyEditorActions(scene::Scene& scene, const Engine& engine, EditorState& state, const EditorActions& actions)
    -> Result<void>
{
    if (auto result = applySceneEdits(scene, actions.scene); !result)
    {
        return result;
    }
    if (auto result = applyContentActions(scene, engine, actions); !result)
    {
        return result;
    }
    applyDebugActions(state, actions);
    if (auto result = applySettings(scene, state, actions); !result)
    {
        return result;
    }
    if (hasChanges(actions))
    {
        state.error.clear();
    }
    return {};
}

auto updateEditorCamera(scene::Scene& scene, const EditorState& state, float deltaSeconds) -> Result<void>
{
    return updateCameraPose(scene, state, deltaSeconds);
}

auto appendDebugVisuals(scene::Scene& scene, const Engine& engine, RenderView& view, const EditorState& state)
    -> Result<void>
{
    if (state.debugMarkers.empty() && !state.showLightGizmos && !state.showCameraFrustum)
    {
        return {};
    }
    auto draw = tools::debug::Draw {};
    if (state.showLightGizmos)
    {
        if (auto result = appendLightVisuals(scene, scene.getSnapshot(), draw); !result)
        {
            return result;
        }
    }
    if (state.showCameraFrustum)
    {
        addCameraFrustum(view.camera, draw);
    }
    addDebugMarkers(state, draw);
    return draw.appendTo(engine, view);
}
}
