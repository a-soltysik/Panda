#include <imgui.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <expected>
#include <glm/ext/quaternion_float.hpp>
#include <glm/ext/quaternion_geometric.hpp>
#include <glm/ext/quaternion_trigonometric.hpp>
#include <glm/ext/vector_float3.hpp>
#include <glm/geometric.hpp>
#include <glm/trigonometric.hpp>
#include <panda/Error.hpp>
#include <panda/math/Transform.hpp>
#include <panda/tools/camera/Navigation.hpp>

namespace panda::tools::camera
{
using panda::math::Transform;

namespace
{
auto isFinite(float value) -> bool
{
    return std::isfinite(value);
}

auto isNamedKey(ImGuiKey key) -> bool
{
    return key >= ImGuiKey_NamedKey_BEGIN && key < ImGuiKey_NamedKey_END;
}

auto keyDown(ImGuiKey key) -> bool
{
    return ImGui::IsKeyDown(key);
}

auto keyAxis(ImGuiKey positive, ImGuiKey negative) -> float
{
    return static_cast<float>(keyDown(positive)) - static_cast<float>(keyDown(negative));
}

auto hasDuplicateKeys(std::array<ImGuiKey, 6> keys) -> bool
{
    std::ranges::sort(keys);
    return std::ranges::adjacent_find(keys) != keys.end();
}

auto validateMovementKeys(const NavigationBindings& bindings) -> Result<void>
{
    const auto keys =
        std::array {bindings.forward, bindings.backward, bindings.left, bindings.right, bindings.up, bindings.down};
    if (std::ranges::any_of(keys, [](ImGuiKey key) {
            return !isNamedKey(key);
        }))
    {
        return std::unexpected {makeError(ErrorCode::InvalidArgument, "Camera movement needs named ImGui keys")};
    }
    if (hasDuplicateKeys(keys))
    {
        return std::unexpected {makeError(ErrorCode::InvalidArgument, "Camera movement keys must be unique")};
    }
    return {};
}

auto validateNavigationSettings(const NavigationBindings& bindings) -> Result<void>
{
    if (bindings.lookButton < 0 || bindings.lookButton >= ImGuiMouseButton_COUNT ||
        !isFinite(bindings.speedMetersPerSecond) || bindings.speedMetersPerSecond <= 0.0F ||
        !isFinite(bindings.lookRadiansPerPixel) || bindings.lookRadiansPerPixel <= 0.0F)
    {
        return std::unexpected {makeError(ErrorCode::InvalidArgument, "Camera navigation tuning is invalid")};
    }
    return {};
}

auto validate(const NavigationBindings& bindings) -> Result<void>
{
    if (const auto keys = validateMovementKeys(bindings); !keys)
    {
        return keys;
    }
    return validateNavigationSettings(bindings);
}

void applyKeyboardMovement(panda::math::Transform& pose,
                           const NavigationBindings& bindings,
                           const ImGuiIO& imguiIo,
                           float deltaSeconds)
{
    if (imguiIo.WantCaptureKeyboard || imguiIo.WantTextInput)
    {
        return;
    }
    const auto forward = pose.rotation * glm::vec3 {0.0F, 0.0F, -1.0F};
    const auto right = pose.rotation * glm::vec3 {1.0F, 0.0F, 0.0F};
    const auto worldUp = glm::vec3 {0.0F, 1.0F, 0.0F};
    auto direction = forward * keyAxis(bindings.forward, bindings.backward);
    direction += right * keyAxis(bindings.right, bindings.left);
    direction += worldUp * keyAxis(bindings.up, bindings.down);
    if (glm::dot(direction, direction) > 0.0F)
    {
        direction = glm::normalize(direction);
        pose.position += direction * bindings.speedMetersPerSecond * std::min(deltaSeconds, 0.1F);
    }
}

void applyMouseLook(panda::math::Transform& pose, const NavigationBindings& bindings, const ImGuiIO& imguiIo)
{
    if (imguiIo.WantCaptureMouse || !ImGui::IsMouseDown(bindings.lookButton) ||
        (imguiIo.MouseDelta.x == 0.0F && imguiIo.MouseDelta.y == 0.0F))
    {
        return;
    }
    static constexpr auto maxPitch = glm::radians(89.0F);
    const auto forward = pose.rotation * glm::vec3 {0.0F, 0.0F, -1.0F};
    const auto pitch = std::asin(std::clamp(forward.y, -1.0F, 1.0F));
    auto pitchDelta =
        (bindings.invertMouseY ? imguiIo.MouseDelta.y : -imguiIo.MouseDelta.y) * bindings.lookRadiansPerPixel;
    pitchDelta = std::clamp(pitch + pitchDelta, -maxPitch, maxPitch) - pitch;
    const auto yaw = -imguiIo.MouseDelta.x * bindings.lookRadiansPerPixel;
    const auto yawed = glm::normalize(glm::angleAxis(yaw, glm::vec3 {0.0F, 1.0F, 0.0F}) * pose.rotation);
    const auto localRight = yawed * glm::vec3 {1.0F, 0.0F, 0.0F};
    pose.rotation = glm::normalize(glm::angleAxis(pitchDelta, localRight) * yawed);
}
}

auto navigate(const panda::math::Transform& pose, const NavigationBindings& bindings, float deltaSeconds)
    -> Result<panda::math::Transform>
{
    if (const auto valid = validate(bindings); !valid)
    {
        return std::unexpected {valid.error()};
    }
    if (!isFinite(deltaSeconds) || deltaSeconds < 0.0F)
    {
        return std::unexpected {
            makeError(ErrorCode::InvalidArgument, "Camera delta time must be finite and nonnegative")};
    }
    if (ImGui::GetCurrentContext() == nullptr)
    {
        return std::unexpected {makeError(ErrorCode::InvalidArgument, "Camera navigation needs an active ImGui frame")};
    }

    auto result = pose;
    const auto& imguiIo = ImGui::GetIO();
    applyKeyboardMovement(result, bindings, imguiIo, deltaSeconds);
    applyMouseLook(result, bindings, imguiIo);
    return result;
}
}
