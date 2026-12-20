// clang-format off
#include "VulkanHpp.hpp" // IWYU pragma: keep
// clang-format on

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <memory>
#include <panda/Error.hpp>
#include <panda/diagnostics/Assert.hpp>
#include <panda/geometry/Geometry.hpp>
#include <panda/resources/Buffer.hpp>
#include <panda/resources/Mesh.hpp>
#include <panda/resources/Texture.hpp>
#include <panda/submission/CompletionPoint.hpp>
#include <panda/submission/UploadBatch.hpp>
#include <span>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

#include "resources/BufferResource.hpp"
#include "resources/MeshResource.hpp"
#include "resources/TextureResource.hpp"
#include "upload/UploadBatchImpl.hpp"

namespace panda::submission
{
UploadBatch::UploadBatch() = default;

UploadBatch::UploadBatch(std::unique_ptr<detail::UploadBatchImpl> impl)
    : _impl {std::move(impl)}
{
}

UploadBatch::UploadBatch(UploadBatch&& other) noexcept = default;
auto UploadBatch::operator=(UploadBatch&& other) noexcept -> UploadBatch& = default;
UploadBatch::~UploadBatch() = default;

auto UploadBatch::isValid() const noexcept -> bool
{
    return _impl != nullptr;
}

auto UploadBatch::write(const panda::resources::Buffer& destination,
                        std::uint64_t offsetBytes,
                        std::span<const std::byte> bytes) -> Result<void>
{
    expect(_impl != nullptr, "Cannot use an empty or moved-from UploadBatch");
    return _impl->write(detail::BufferResource::getResource(destination), offsetBytes, bytes);
}

auto UploadBatch::write(const panda::resources::Mesh& destination,
                        std::span<const std::byte> vertexBytes,
                        std::span<const std::byte> indexBytes) -> Result<void>
{
    expect(_impl != nullptr, "Cannot use an empty or moved-from UploadBatch");
    return _impl->write(detail::MeshResource::getResource(destination), vertexBytes, indexBytes);
}

auto UploadBatch::write(const panda::resources::Mesh& destination, const panda::geometry::Geometry& geometry)
    -> Result<void>
{
    expect(_impl != nullptr, "Cannot use an empty or moved-from UploadBatch");
    if (geometry.indices.valueless_by_exception())
    {
        return std::unexpected {makeError(ErrorCode::InvalidArgument, "Geometry indices have no value")};
    }
    if (destination.getVertexStrideBytes() != panda::geometry::standardMeshVertexStrideBytes ||
        !std::ranges::equal(destination.getVertexAttributes(), panda::geometry::standardMeshVertexAttributes))
    {
        return std::unexpected {makeError(ErrorCode::InvalidArgument, "Mesh does not match standard geometry")};
    }
    return std::visit(
        [this, &destination, &geometry]<typename Index>(const std::vector<Index>& indices) -> Result<void> {
            const auto type = std::is_same_v<Index, std::uint16_t> ? panda::resources::MeshIndexType::UInt16
                                                                   : panda::resources::MeshIndexType::UInt32;
            if (!indices.empty() && destination.getIndexType() != type)
            {
                return std::unexpected {
                    makeError(ErrorCode::InvalidArgument, "Mesh index type does not match geometry")};
            }
            if (std::ranges::any_of(indices, [&geometry](auto index) {
                    return index >= geometry.vertices.size();
                }))
            {
                return std::unexpected {
                    makeError(ErrorCode::InvalidArgument, "Geometry index is outside the vertex array")};
            }
            return write(destination, std::as_bytes(std::span {geometry.vertices}), std::as_bytes(std::span {indices}));
        },
        geometry.indices);
}

auto UploadBatch::write(const panda::resources::Texture& destination,
                        std::span<const std::byte> bytes,
                        std::uint64_t sourceRowStrideBytes) -> Result<void>
{
    expect(_impl != nullptr, "Cannot use an empty or moved-from UploadBatch");
    if (destination.getType() == panda::resources::TextureType::CubeMap)
    {
        return std::unexpected {
            makeError(ErrorCode::InvalidArgument, "Cubemap uploads must specify a face with TextureUploadRegion")};
    }
    const auto extent = destination.getExtent();
    return write(destination,
                 bytes,
                 TextureUploadRegion {.extent = extent, .sourceRowStrideBytes = sourceRowStrideBytes});
}

auto UploadBatch::write(const panda::resources::Texture& destination,
                        std::span<const std::byte> bytes,
                        const TextureUploadRegion& region) -> Result<void>
{
    expect(_impl != nullptr, "Cannot use an empty or moved-from UploadBatch");
    return _impl->write(detail::TextureResource::getResource(destination), bytes, region);
}

auto UploadBatch::submit() -> Result<CompletionPoint>
{
    expect(_impl != nullptr, "Cannot use an empty or moved-from UploadBatch");
    auto submitted = _impl->submit();
    if (submitted)
    {
        _impl.reset();
    }
    return submitted;
}
}
