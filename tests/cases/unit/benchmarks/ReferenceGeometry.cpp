#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <panda_bench/ReferenceGeometry.hpp>
#include <variant>
#include <vector>

TEST(BenchmarkReferenceGeometry, BuildsTheSpecifiedGrid)
{
    constexpr auto vertexColumnCount = std::size_t {101};
    constexpr auto vertexRowCount = std::size_t {51};
    constexpr auto indexColumnCount = std::size_t {100};
    constexpr auto indexRowCount = std::size_t {50};
    constexpr auto indicesPerQuad = std::size_t {6};
    const auto geometry = panda_bench::createReferenceGeometry();
    ASSERT_EQ(geometry.vertices.size(), vertexColumnCount * vertexRowCount);
    ASSERT_TRUE(std::holds_alternative<std::vector<std::uint16_t>>(geometry.indices));
    const auto& indices = std::get<std::vector<std::uint16_t>>(geometry.indices);
    ASSERT_EQ(indices.size(), indexColumnCount * indexRowCount * indicesPerQuad);
    EXPECT_EQ((std::vector<std::uint16_t> {indices.begin(), indices.begin() + 6}),
              (std::vector<std::uint16_t> {0, 102, 1, 0, 101, 102}));
    EXPECT_FLOAT_EQ(geometry.vertices.front().position.x, -0.5F);
    EXPECT_FLOAT_EQ(geometry.vertices.back().position.z, 0.5F);
    constexpr auto centerIndex = std::size_t {25} + (std::size_t {25} * vertexColumnCount);
    EXPECT_NEAR(geometry.vertices[centerIndex].position.y, -0.05F, 0.000001F);
    for (const auto index : indices)
    {
        EXPECT_LT(index, geometry.vertices.size());
    }
}

TEST(BenchmarkReferenceGeometry, BuildsTheSpecifiedSrgbChecker)
{
    constexpr auto checkerExtent = std::size_t {512};
    constexpr auto tileExtent = std::size_t {64};
    constexpr auto bytesPerPixel = std::size_t {4};
    const auto pixels = panda_bench::createReferenceChecker();
    ASSERT_EQ(pixels.size(), checkerExtent * checkerExtent * bytesPerPixel);
    EXPECT_EQ(pixels[0], std::byte {0xc4});
    EXPECT_EQ(pixels[3], std::byte {0xff});
    EXPECT_EQ(pixels[tileExtent * bytesPerPixel], std::byte {0x40});
    EXPECT_EQ(pixels[((tileExtent * checkerExtent) + tileExtent) * bytesPerPixel], std::byte {0xc4});
}
