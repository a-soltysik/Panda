// clang-format off
#include "VulkanHpp.hpp" // IWYU pragma: keep
// clang-format on

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <panda/resources/Buffer.hpp>
#include <utility>

#include "vulkan/resources/BufferResource.hpp"

namespace panda::resources
{
Buffer::Buffer() = default;
Buffer::Buffer(const Buffer& other) = default;
auto Buffer::operator=(const Buffer& other) -> Buffer& = default;
Buffer::Buffer(Buffer&& other) noexcept = default;
auto Buffer::operator=(Buffer&& other) noexcept -> Buffer& = default;
Buffer::~Buffer() = default;

Buffer::Buffer(std::shared_ptr<detail::BufferResource> resource)
    : _resource {std::move(resource)}
{
}

auto Buffer::isValid() const noexcept -> bool
{
    return _resource != nullptr;
}

auto Buffer::getSizeBytes() const noexcept -> std::uint64_t
{
    return _resource ? _resource->getSize() : 0;
}

auto Buffer::operator==(const Buffer& other) const noexcept -> bool
{
    return _resource == other._resource;
}
}

namespace std
{
auto hash<panda::resources::Buffer>::operator()(const panda::resources::Buffer& buffer) const noexcept -> std::size_t
{
    return hash<const void*> {}(buffer._resource.get());
}
}
