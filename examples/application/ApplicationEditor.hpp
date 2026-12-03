#pragma once

#include <array>
#include <cstdint>
#include <glm/vec3.hpp>
#include <glm/vec4.hpp>
#include <optional>
#include <panda/Engine.hpp>
#include <panda/base/Error.hpp>
#include <panda/rendering/RenderView.hpp>
#include <panda/scene/Scene.hpp>
#include <panda/scene/SceneSnapshot.hpp>
#include <panda/tools/camera/Navigation.hpp>
#include <panda/tools/debug/Draw.hpp>
#include <string>
#include <utility>
#include <variant>
#include <vector>

namespace panda::application
{
using CameraLens = std::variant<scene::PerspectiveCamera, scene::OrthographicCamera>;

struct SceneEdits
{
    std::optional<std::pair<scene::ObjectId, Transform>> transform;
    std::optional<std::pair<scene::ObjectId, CameraLens>> camera;
    std::optional<std::pair<scene::ObjectId, scene::Light>> light;
    std::optional<std::pair<scene::ObjectId, bool>> visible;
    std::optional<std::pair<scene::MaterialId, Material>> material;
    std::optional<scene::ObjectId> makeMaterialUnique;
    std::optional<scene::ObjectId> activeCamera;
};

struct LightCreation
{
    scene::Light light;
    glm::vec3 position;
};

struct DebugMarker
{
    enum class Kind : std::uint8_t
    {
        Point,
        Sphere,
        Vector,
        Label
    };

    Kind kind {Kind::Point};
    glm::vec3 position {};
    glm::vec3 vector {0.0F, 1.0F, 0.0F};
    glm::vec4 color {1.0F, 0.8F, 0.1F, 1.0F};
    float size {0.5F};
    std::string label;
};

enum class BindingAction : std::uint8_t
{
    Forward,
    Backward,
    Left,
    Right,
    Up,
    Down,
    Look
};

struct EditorActions
{
    SceneEdits scene;
    std::vector<LightCreation> lights;
    std::optional<std::string> importPath;
    std::vector<DebugMarker> debugMarkers;
    bool clearDebugMarkers {false};
    bool applySettings {false};
    bool resetSettings {false};
};

struct EditorState
{
    std::optional<scene::ObjectId> selectedObject;
    panda::tools::camera::NavigationBindings cameraBindings;
    std::optional<BindingAction> bindingCapture;
    scene::SceneSettings appliedSettings;
    scene::SceneSettings stagedSettings;
    std::array<char, 512> modelPath {};
    std::array<char, 96> debugLabel {"Marker"};
    glm::vec3 debugPosition {0.0F, 1.0F, 0.0F};
    glm::vec3 debugVector {0.0F, 1.0F, 0.0F};
    float debugSize {0.5F};
    bool showLightGizmos {false};
    bool showCameraFrustum {false};
    glm::vec3 lightPosition {0.0F, 1.0F, 0.0F};
    std::vector<DebugMarker> debugMarkers;
    std::string error;
};

/// @brief Draws the application's Scene, Inspector, camera, model, debug and settings panels.
[[nodiscard]] auto drawApplicationEditor(const scene::SceneSnapshot& snapshot, EditorState& state) -> EditorActions;

/// @brief Applies UI intents during the update phase; each Scene setter validates and commits one edit atomically.
[[nodiscard]] auto applyEditorActions(scene::Scene& scene,
                                      const Engine& engine,
                                      EditorState& state,
                                      const EditorActions& actions) -> Result<void>;

/// @brief Moves the active camera pose through the independent camera navigation utility.
[[nodiscard]] auto updateEditorCamera(scene::Scene& scene, const EditorState& state, float deltaSeconds)
    -> Result<void>;

/// @brief Adds enabled light/camera gizmos and application-owned markers to one render view.
[[nodiscard]] auto appendDebugVisuals(scene::Scene& scene,
                                      const Engine& engine,
                                      RenderView& view,
                                      const EditorState& state) -> Result<void>;
}
