// clang-format off
#include "VulkanHpp.hpp" // IWYU pragma: keep
// clang-format on

#include "MeshLayout.hpp"

#include <algorithm>
#include <cstdint>
#include <expected>
#include <numeric>
#include <optional>
#include <panda/Error.hpp>
#include <panda/geometry/VertexLayout.hpp>
#include <panda/resources/Mesh.hpp>
#include <utility>
#include <vector>

namespace panda::core::vulkan::resources
{
namespace
{
auto indexElementSize(panda::resources::MeshIndexType type) -> std::optional<std::uint64_t>
{
    switch (type)
    {
    case panda::resources::MeshIndexType::UInt16:
        return 2;
    case panda::resources::MeshIndexType::UInt32:
        return 4;
    }
    return std::nullopt;
}

auto calculateIndexSize(const std::optional<panda::resources::MeshIndexDesc>& indices) -> Result<std::uint64_t>
{
    if (!indices)
    {
        return 0;
    }
    if (indices->count == 0)
    {
        return std::unexpected {makeError(ErrorCode::InvalidArgument, "Mesh index count must be nonzero")};
    }
    const auto elementSize = indexElementSize(indices->type);
    if (!elementSize)
    {
        return std::unexpected {makeError(ErrorCode::InvalidArgument, "Mesh index type is invalid")};
    }
    return static_cast<std::uint64_t>(indices->count) * *elementSize;
}

auto attributeSize(panda::geometry::VertexAttributeFormat format) -> std::optional<std::uint32_t>
{
    switch (format)
    {
    case panda::geometry::VertexAttributeFormat::Float2:
        return 8;
    case panda::geometry::VertexAttributeFormat::Float3:
        return 12;
    case panda::geometry::VertexAttributeFormat::Float4:
        return 16;
    }
    return std::nullopt;
}

auto expectedFormat(panda::geometry::VertexAttributeSemantic semantic)
    -> std::optional<panda::geometry::VertexAttributeFormat>
{
    switch (semantic)
    {
    case panda::geometry::VertexAttributeSemantic::Position:
    case panda::geometry::VertexAttributeSemantic::Normal:
        return panda::geometry::VertexAttributeFormat::Float3;
    case panda::geometry::VertexAttributeSemantic::TexCoord0:
        return panda::geometry::VertexAttributeFormat::Float2;
    case panda::geometry::VertexAttributeSemantic::Tangent:
    case panda::geometry::VertexAttributeSemantic::Color:
        return panda::geometry::VertexAttributeFormat::Float4;
    }
    return std::nullopt;
}

struct ValidatedAttribute
{
    panda::geometry::VertexAttributeSemantic semantic;
    std::uint64_t start;
    std::uint64_t end;
};

auto validateAttribute(const panda::geometry::VertexAttribute& attribute, std::uint32_t vertexStride)
    -> Result<ValidatedAttribute>
{
    const auto size = attributeSize(attribute.format);
    const auto format = expectedFormat(attribute.semantic);
    if (!size || !format || attribute.format != *format ||
        static_cast<std::uint64_t>(attribute.offsetBytes) + *size > vertexStride)
    {
        return std::unexpected {makeError(ErrorCode::InvalidArgument, "Mesh vertex attribute is invalid")};
    }
    const auto start = static_cast<std::uint64_t>(attribute.offsetBytes);
    return ValidatedAttribute {.semantic = attribute.semantic, .start = start, .end = start + *size};
}

auto hasPosition(const std::vector<ValidatedAttribute>& attributes) -> bool
{
    return std::ranges::any_of(attributes, [](const auto& attribute) {
        return attribute.semantic == panda::geometry::VertexAttributeSemantic::Position;
    });
}

auto vertexAttributeMask(const std::vector<panda::geometry::VertexAttribute>& attributes) -> std::uint32_t
{
    return std::accumulate(attributes.begin(),
                           attributes.end(),
                           std::uint32_t {},
                           [](auto mask, const auto& attribute) {
                               return mask | (std::uint32_t {1} << std::to_underlying(attribute.semantic));
                           });
}

auto validateNonOverlappingAttributes(std::vector<ValidatedAttribute>& attributes) -> Result<void>
{
    std::ranges::sort(attributes, {}, &ValidatedAttribute::start);
    const auto overlap = std::ranges::adjacent_find(attributes, [](const auto& left, const auto& right) {
        return left.end > right.start;
    });
    if (overlap != attributes.end())
    {
        return std::unexpected {makeError(ErrorCode::InvalidArgument, "Mesh vertex attributes overlap")};
    }
    return {};
}

auto appendValidatedAttribute(const panda::geometry::VertexAttribute& attribute,
                              std::uint32_t vertexStride,
                              std::vector<ValidatedAttribute>& attributes) -> Result<void>
{
    const auto validated = validateAttribute(attribute, vertexStride);
    if (!validated)
    {
        return std::unexpected {validated.error()};
    }
    if (std::ranges::any_of(attributes, [&attribute](const auto& existing) {
            return existing.semantic == attribute.semantic;
        }))
    {
        return std::unexpected {makeError(ErrorCode::InvalidArgument, "Mesh vertex attribute is invalid")};
    }
    attributes.push_back(*validated);
    return {};
}

auto validateAttributes(const panda::resources::MeshDesc& description) -> Result<void>
{
    if (description.attributes.empty())
    {
        return {};
    }

    auto attributes = std::vector<ValidatedAttribute> {};
    attributes.reserve(description.attributes.size());
    for (const auto& attribute : description.attributes)
    {
        if (const auto appended = appendValidatedAttribute(attribute, description.vertexStrideBytes, attributes);
            !appended)
        {
            return appended;
        }
    }
    if (!hasPosition(attributes))
    {
        return std::unexpected {makeError(ErrorCode::InvalidArgument, "Renderable mesh layout requires a position")};
    }
    return validateNonOverlappingAttributes(attributes);
}
}

auto MeshLayout::create(panda::resources::MeshDesc description) -> Result<MeshLayout>
{
    if (description.vertexCount == 0 || description.vertexStrideBytes == 0)
    {
        return std::unexpected {makeError(ErrorCode::InvalidArgument, "Mesh vertices require a count and stride")};
    }
    if (const auto attributes = validateAttributes(description); !attributes)
    {
        return std::unexpected {attributes.error()};
    }
    const auto indexSize = calculateIndexSize(description.indices);
    if (!indexSize)
    {
        return std::unexpected {indexSize.error()};
    }
    const auto vertexSize = static_cast<std::uint64_t>(description.vertexCount) * description.vertexStrideBytes;
    auto layout = MeshLayout {};
    layout._description = std::move(description);
    layout._vertexAttributeMask = vertexAttributeMask(layout._description.attributes);
    layout._vertexSize = vertexSize;
    layout._indexSize = *indexSize;
    return layout;
}

auto MeshLayout::getVertexCount() const noexcept -> std::uint32_t
{
    return _description.vertexCount;
}

auto MeshLayout::getVertexStride() const noexcept -> std::uint32_t
{
    return _description.vertexStrideBytes;
}

auto MeshLayout::getVertexAttributes() const noexcept -> const std::vector<panda::geometry::VertexAttribute>&
{
    return _description.attributes;
}

auto MeshLayout::hasVertexAttribute(panda::geometry::VertexAttributeSemantic semantic) const noexcept -> bool
{
    return (_vertexAttributeMask & (std::uint32_t {1} << std::to_underlying(semantic))) != 0;
}

auto MeshLayout::getVertexSize() const noexcept -> std::uint64_t
{
    return _vertexSize;
}

auto MeshLayout::getIndices() const noexcept -> const std::optional<panda::resources::MeshIndexDesc>&
{
    return _description.indices;
}

auto MeshLayout::getIndexSize() const noexcept -> std::uint64_t
{
    return _indexSize;
}
}
