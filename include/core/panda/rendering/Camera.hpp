#pragma once

/// @file
/// Camera lens descriptions and stateless render-camera construction.

#include <glm/ext/vector_float3.hpp>
#include <panda/Error.hpp>
#include <panda/rendering/RenderView.hpp>
#include <variant>

namespace panda::rendering
{
/// @brief Perspective projection attached to a scene object or render camera.
struct PerspectiveLens
{
    /// Vertical field of view in radians.
    float verticalFieldOfViewRadians {1.04719755F};
    /// Positive near clipping distance in meters.
    float nearPlane {0.05F};
    /// Far clipping distance in meters, greater than nearPlane.
    float farPlane {1000.0F};
};

/// @brief Orthographic projection attached to a scene object or render camera.
struct OrthographicLens
{
    /// Positive vertical span in meters.
    float height {10.0F};
    /// Positive near clipping distance in meters.
    float nearPlane {0.05F};
    /// Far clipping distance in meters, greater than nearPlane.
    float farPlane {1000.0F};
};

/// @brief Perspective or orthographic camera projection.
using CameraLens = std::variant<PerspectiveLens, OrthographicLens>;

/// @brief Inputs for constructing a right-handed camera looking from position to target.
struct CameraDesc
{
    /// Camera position in world space.
    glm::vec3 position {};
    /// World-space point the camera looks at.
    glm::vec3 target {0.0F, 0.0F, -1.0F};
    /// World-space direction that defines camera up.
    glm::vec3 up {0.0F, 1.0F, 0.0F};
    /// View width divided by height.
    float aspectRatio {1.0F};
    /// Camera projection.
    CameraLens lens {PerspectiveLens {}};
};

/// @brief Creates a validated right-handed render camera.
/// @param description Camera pose, aspect ratio and projection parameters.
/// @return A RenderCamera or InvalidArgument for invalid projection or pose data.
[[nodiscard]] auto createRenderCamera(const CameraDesc& description) -> Result<RenderCamera>;
}
