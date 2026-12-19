#include <cmath>
#include <expected>
#include <glm/ext/matrix_transform.hpp>
#include <glm/ext/vector_float3.hpp>
#include <glm/geometric.hpp>
#include <panda/Overloaded.hpp>
#include <panda/base/Error.hpp>
#include <panda/math/Projection.hpp>
#include <panda/rendering/Camera.hpp>
#include <panda/rendering/RenderView.hpp>
#include <variant>

#include "Math.hpp"

namespace panda
{
namespace
{
using detail::isFinite;

auto isValidLookAt(glm::vec3 position, glm::vec3 target, glm::vec3 up) -> bool
{
    if (!isFinite(position) || !isFinite(target) || !isFinite(up))
    {
        return false;
    }
    const auto direction = target - position;
    const auto right = glm::cross(direction, up);
    const auto directionLengthSquared = glm::dot(direction, direction);
    const auto rightLengthSquared = glm::dot(right, right);
    return isFinite(direction) && isFinite(right) && std::isfinite(directionLengthSquared) &&
           directionLengthSquared > 0.0F && std::isfinite(rightLengthSquared) && rightLengthSquared > 0.0F;
}
}

auto createRenderCamera(const CameraDesc& description) -> Result<RenderCamera>
{
    if (!isValidLookAt(description.position, description.target, description.up))
    {
        return std::unexpected {makeError(ErrorCode::InvalidArgument, "Invalid camera pose")};
    }
    const auto projection =
        std::visit(::panda::detail::Overloaded {[&description](const PerspectiveLens& lens) {
                                                    return createPerspectiveProjection(lens.verticalFieldOfViewRadians,
                                                                                       description.aspectRatio,
                                                                                       lens.nearPlane,
                                                                                       lens.farPlane);
                                                },
                                                [&description](const OrthographicLens& lens) {
                                                    return createOrthographicProjection(lens.height,
                                                                                        description.aspectRatio,
                                                                                        lens.nearPlane,
                                                                                        lens.farPlane);
                                                }},
                   description.lens);
    if (!projection)
    {
        return std::unexpected {projection.error()};
    }
    const auto viewProjection = *projection * glm::lookAtRH(description.position, description.target, description.up);
    if (!isFinite(viewProjection))
    {
        return std::unexpected {makeError(ErrorCode::InvalidArgument, "Camera matrix is not finite")};
    }
    return RenderCamera {.viewProjection = viewProjection, .position = description.position};
}
}
