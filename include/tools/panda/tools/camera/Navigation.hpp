#pragma once

/// @file
/// Explicit camera-pose navigation from current ImGui input.

#include <imgui.h>

#include <glm/vec2.hpp>
#include <panda/Error.hpp>
#include <panda/math/Transform.hpp>

namespace panda::tools::camera
{
/// @brief Keyboard, mouse and speed settings for free camera navigation.
struct NavigationBindings
{
    /// Key that moves along the camera's forward direction.
    ImGuiKey forward {ImGuiKey_W};
    /// Key that moves opposite the camera's forward direction.
    ImGuiKey backward {ImGuiKey_S};
    /// Key that moves opposite the camera's right direction.
    ImGuiKey left {ImGuiKey_A};
    /// Key that moves along the camera's right direction.
    ImGuiKey right {ImGuiKey_D};
    /// Key that moves along world up.
    ImGuiKey up {ImGuiKey_E};
    /// Key that moves along world down.
    ImGuiKey down {ImGuiKey_Q};
    /// Mouse button held to rotate the camera.
    ImGuiMouseButton lookButton {ImGuiMouseButton_Right};
    /// Camera movement speed in meters per second.
    float speedMetersPerSecond {5.0F};
    /// Mouse-look rotation in radians per pixel.
    float lookRadiansPerPixel {0.003F};
    /// Reverses the vertical mouse-look direction when enabled.
    bool invertMouseY {false};
};

/// @brief Applies current ImGui key and mouse state to a pose and returns the new pose.
/// Input owned by ImGui is ignored. Call from an active ImGui frame.
/// @param pose Pose to update without modifying the caller's value.
/// @param bindings Keys, mouse button and movement sensitivity.
/// @param deltaSeconds Elapsed frame time in seconds; must be finite and nonnegative.
/// @return Updated pose, or InvalidArgument for invalid settings, time or missing ImGui frame.
[[nodiscard]] auto navigate(const math::Transform& pose, const NavigationBindings& bindings, float deltaSeconds)
    -> Result<math::Transform>;
}
