// clang-format off
#include "VulkanHpp.hpp" // IWYU pragma: keep
// clang-format on

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <panda/geometry/VertexLayout.hpp>
#include <panda/resources/Mesh.hpp>
#include <span>
#include <utility>

#include "ResourceId.hpp"
#include "vulkan/resources/MeshResource.hpp"

namespace panda::resources
{
Mesh::Mesh() = default;
Mesh::Mesh(const Mesh& other) = default;
auto Mesh::operator=(const Mesh& other) -> Mesh& = default;
Mesh::Mesh(Mesh&& other) noexcept = default;
auto Mesh::operator=(Mesh&& other) noexcept -> Mesh& = default;
Mesh::~Mesh() = default;

Mesh::Mesh(std::shared_ptr<detail::MeshResource> resource)
    : _resource {std::move(resource)},
      _id {detail::allocateResourceId()}
{
}

auto Mesh::isValid() const noexcept -> bool
{
    return _resource != nullptr;
}

auto Mesh::getId() const noexcept -> std::uint64_t
{
    return isValid() ? _id : 0;
}

auto Mesh::operator==(const Mesh& other) const noexcept -> bool
{
    return _resource == other._resource;
}

auto Mesh::getVertexCount() const noexcept -> std::uint32_t
{
    return _resource ? _resource->getLayout().getVertexCount() : 0;
}

auto Mesh::getVertexStrideBytes() const noexcept -> std::uint32_t
{
    return _resource ? _resource->getLayout().getVertexStride() : 0;
}

auto Mesh::getVertexAttributes() const noexcept -> std::span<const panda::geometry::VertexAttribute>
{
    return _resource ? std::span {_resource->getLayout().getVertexAttributes()}
                     : std::span<const panda::geometry::VertexAttribute> {};
}

auto Mesh::getVertexSizeBytes() const noexcept -> std::uint64_t
{
    return _resource ? _resource->getLayout().getVertexSize() : 0;
}

auto Mesh::getIndexCount() const noexcept -> std::uint32_t
{
    return _resource && _resource->getLayout().getIndices() ? _resource->getLayout().getIndices()->count : 0;
}

auto Mesh::getIndexType() const noexcept -> std::optional<MeshIndexType>
{
    return _resource && _resource->getLayout().getIndices() ? std::optional {_resource->getLayout().getIndices()->type}
                                                            : std::nullopt;
}

auto Mesh::getIndexSizeBytes() const noexcept -> std::uint64_t
{
    return _resource ? _resource->getLayout().getIndexSize() : 0;
}

}

namespace std
{
auto hash<panda::resources::Mesh>::operator()(const panda::resources::Mesh& mesh) const noexcept -> std::size_t
{
    return hash<const void*> {}(mesh._resource.get());
}
}
