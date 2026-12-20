#include <cstddef>
#include <functional>
#include <glm/ext/vector_uint2.hpp>
#include <memory>
#include <panda/rendering/OffscreenTarget.hpp>
#include <utility>

#include "vulkan/resources/OffscreenTargetResource.hpp"

namespace panda::rendering
{
OffscreenTarget::OffscreenTarget() = default;
OffscreenTarget::OffscreenTarget(const OffscreenTarget& other) = default;
auto OffscreenTarget::operator=(const OffscreenTarget& other) -> OffscreenTarget& = default;
OffscreenTarget::OffscreenTarget(OffscreenTarget&& other) noexcept = default;
auto OffscreenTarget::operator=(OffscreenTarget&& other) noexcept -> OffscreenTarget& = default;
OffscreenTarget::~OffscreenTarget() = default;

OffscreenTarget::OffscreenTarget(std::shared_ptr<panda::detail::OffscreenTargetResource> resource)
    : _resource {std::move(resource)}
{
}

auto OffscreenTarget::isValid() const noexcept -> bool
{
    return _resource != nullptr;
}

auto OffscreenTarget::getExtent() const noexcept -> glm::uvec2
{
    if (!_resource)
    {
        return {};
    }
    const auto extent = _resource->getExtent();
    return {extent.width, extent.height};
}

auto OffscreenTarget::operator==(const OffscreenTarget& other) const noexcept -> bool
{
    return _resource == other._resource;
}
}

namespace std
{
auto hash<panda::rendering::OffscreenTarget>::operator()(const panda::rendering::OffscreenTarget& target) const noexcept
    -> std::size_t
{
    return hash<const void*> {}(target._resource.get());
}
}
