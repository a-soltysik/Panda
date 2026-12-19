#pragma once

/// @file
/// Explicit single-sample SDR render targets.

#include <cstddef>
#include <functional>
#include <glm/vec2.hpp>
#include <memory>

namespace panda
{
class OffscreenTarget;
}

namespace std
{
template <>
struct hash<panda::OffscreenTarget>;
}

namespace panda
{
class ResourceManager;

namespace detail
{
class OffscreenTargetResource;
}

/// @brief Fixed-format offscreen color target creation parameters.
struct OffscreenTargetDesc
{
    /// Nonzero target extent in pixels; x is width and y is height.
    glm::uvec2 extent {};
};

/// @brief Copyable owner of a single-sample SDR offscreen color target. Engine
/// outlives every copy; depth and in-flight use are retained by the renderer.
class OffscreenTarget final
{
public:
    /// @brief Creates an empty handle.
    OffscreenTarget();
    /// @brief Retains the same target without copying its pixels.
    OffscreenTarget(const OffscreenTarget& other);
    /// @brief Releases the previous target and retains other's target.
    auto operator=(const OffscreenTarget& other) -> OffscreenTarget&;
    /// @brief Transfers ownership and leaves other empty.
    OffscreenTarget(OffscreenTarget&& other) noexcept;
    /// @brief Releases the previous target and transfers ownership.
    auto operator=(OffscreenTarget&& other) noexcept -> OffscreenTarget&;
    /// @brief Releases one owner; the last owner destroys the color image and its allocation.
    ~OffscreenTarget();

    /// @brief Reports whether this handle retains a target.
    [[nodiscard]] auto isValid() const noexcept -> bool;
    /// @brief Returns the target extent in pixels (x is width, y is height), or zero for an empty handle.
    [[nodiscard]] auto getExtent() const noexcept -> glm::uvec2;
    /// @brief Compares whether two handles retain the same target resource.
    [[nodiscard]] auto operator==(const OffscreenTarget& other) const noexcept -> bool;

private:
    friend class ResourceManager;
    friend class detail::OffscreenTargetResource;
    friend struct std::hash<panda::OffscreenTarget>;
    explicit OffscreenTarget(std::shared_ptr<detail::OffscreenTargetResource> resource);
    std::shared_ptr<detail::OffscreenTargetResource> _resource;
};
}

namespace std
{
template <>
/// @brief Hashes OffscreenTarget handles for unordered containers.
struct hash<panda::OffscreenTarget>
{
    /// @brief Computes a hash consistent with OffscreenTarget equality.
    /// @param target OffscreenTarget handle to hash.
    /// @return Hash value for the target resource identity.
    [[nodiscard]] auto operator()(const panda::OffscreenTarget& target) const noexcept -> std::size_t;
};
}
