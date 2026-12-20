#pragma once

#include <cstdint>
#include <optional>
#include <panda/Error.hpp>
#include <panda/geometry/VertexLayout.hpp>
#include <panda/resources/Mesh.hpp>
#include <vector>

namespace panda::core::vulkan::resources
{
using panda::geometry::VertexAttribute;
using panda::geometry::VertexAttributeSemantic;
using panda::resources::MeshDesc;
using panda::resources::MeshIndexDesc;

class MeshLayout final
{
public:
    [[nodiscard]] static auto create(panda::resources::MeshDesc description) -> Result<MeshLayout>;
    [[nodiscard]] auto getVertexCount() const noexcept -> std::uint32_t;
    [[nodiscard]] auto getVertexStride() const noexcept -> std::uint32_t;
    [[nodiscard]] auto getVertexAttributes() const noexcept -> const std::vector<panda::geometry::VertexAttribute>&;
    [[nodiscard]] auto hasVertexAttribute(panda::geometry::VertexAttributeSemantic semantic) const noexcept -> bool;
    [[nodiscard]] auto getVertexSize() const noexcept -> std::uint64_t;
    [[nodiscard]] auto getIndices() const noexcept -> const std::optional<panda::resources::MeshIndexDesc>&;
    [[nodiscard]] auto getIndexSize() const noexcept -> std::uint64_t;

private:
    MeshLayout() = default;

    panda::resources::MeshDesc _description {};
    std::uint32_t _vertexAttributeMask {0};
    std::uint64_t _vertexSize {0};
    std::uint64_t _indexSize {0};
};
}
