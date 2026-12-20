#include <cmath>
#include <cstddef>
#include <cstdint>
#include <glm/geometric.hpp>
#include <numbers>
#include <panda/geometry/Geometry.hpp>
#include <panda_bench/ReferenceGeometry.hpp>
#include <vector>

namespace panda_bench
{
namespace
{
constexpr auto columns = std::uint32_t {100};
constexpr auto rows = std::uint32_t {50};
constexpr auto verticesPerRow = columns + 1U;
constexpr auto indicesPerCell = std::size_t {6};
constexpr auto bytesPerPixel = std::size_t {4};
constexpr auto amplitude = 0.05F;
constexpr auto frequency = 2.0F * std::numbers::pi_v<float>;
constexpr auto half = 0.5F;
constexpr auto lightCheckerColor = std::byte {0xc4};
constexpr auto darkCheckerColor = std::byte {0x40};
constexpr auto opaqueAlpha = std::byte {0xff};

auto makeVertex(std::uint32_t column, std::uint32_t row) -> panda::geometry::MeshVertex
{
    const auto x = (static_cast<float>(column) / static_cast<float>(columns)) - half;
    const auto z = (static_cast<float>(row) / static_cast<float>(rows)) - half;
    const auto dx = amplitude * frequency * std::cos(frequency * x) * std::cos(frequency * z);
    const auto dz = -amplitude * frequency * std::sin(frequency * x) * std::sin(frequency * z);
    return {
        .position = {x, amplitude * std::sin(frequency * x) * std::cos(frequency * z), z},
        .normal = glm::normalize(glm::vec3 {-dx, 1.0F, -dz}
          ),
        .uv = {x + half, z + half},
        .tangent = glm::vec4 {glm::normalize(glm::vec3 {1.0F, dx, 0.0F}), 1.0F}
    };
}

auto createReferenceVertices() -> std::vector<panda::geometry::MeshVertex>
{
    auto vertices = std::vector<panda::geometry::MeshVertex> {};
    vertices.reserve(static_cast<std::size_t>(verticesPerRow) * static_cast<std::size_t>(rows + 1U));
    for (auto rowIndex = std::uint32_t {}; rowIndex <= rows; ++rowIndex)
    {
        for (auto columnIndex = std::uint32_t {}; columnIndex <= columns; ++columnIndex)
        {
            vertices.push_back(makeVertex(columnIndex, rowIndex));
        }
    }
    return vertices;
}

void appendCellIndices(std::vector<std::uint16_t>& indices, std::uint16_t upperLeft)
{
    const auto upperRight = static_cast<std::uint16_t>(upperLeft + 1U);
    const auto lowerLeft = static_cast<std::uint16_t>(upperLeft + verticesPerRow);
    const auto lowerRight = static_cast<std::uint16_t>(lowerLeft + 1U);
    indices.insert(indices.end(), {upperLeft, lowerRight, upperRight, upperLeft, lowerLeft, lowerRight});
}

auto createReferenceIndices() -> std::vector<std::uint16_t>
{
    auto indices = std::vector<std::uint16_t> {};
    indices.reserve(static_cast<std::size_t>(columns) * static_cast<std::size_t>(rows) * indicesPerCell);
    for (auto rowIndex = std::uint32_t {}; rowIndex < rows; ++rowIndex)
    {
        const auto rowOffset = rowIndex * verticesPerRow;
        for (auto columnIndex = std::uint32_t {}; columnIndex < columns; ++columnIndex)
        {
            const auto upperLeft = static_cast<std::uint16_t>(rowOffset + columnIndex);
            appendCellIndices(indices, upperLeft);
        }
    }
    return indices;
}
}

auto createReferenceGeometry() -> panda::geometry::Geometry
{
    auto geometry = panda::geometry::Geometry {};
    geometry.vertices = createReferenceVertices();
    geometry.indices = createReferenceIndices();
    return geometry;
}

auto createReferenceChecker() -> std::vector<std::byte>
{
    constexpr auto extent = std::size_t {512};
    constexpr auto tileSize = std::size_t {64};
    auto pixels = std::vector<std::byte>(extent * extent * bytesPerPixel);
    for (auto pixelRow = std::size_t {}; pixelRow < extent; ++pixelRow)
    {
        for (auto pixelColumn = std::size_t {}; pixelColumn < extent; ++pixelColumn)
        {
            const auto tileRow = pixelRow / tileSize;
            const auto tileColumn = pixelColumn / tileSize;
            const auto color = ((tileColumn + tileRow) % 2 == 0) ? lightCheckerColor : darkCheckerColor;
            const auto pixelOffset = ((pixelRow * extent) + pixelColumn) * bytesPerPixel;
            pixels[pixelOffset] = color;
            pixels[pixelOffset + 1] = color;
            pixels[pixelOffset + 2] = color;
            pixels[pixelOffset + 3] = opaqueAlpha;
        }
    }
    return pixels;
}
}
