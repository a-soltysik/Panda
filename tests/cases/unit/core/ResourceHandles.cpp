#include <gtest/gtest.h>

#include <functional>
#include <panda/compute/ComputeProgram.hpp>
#include <panda/rendering/GraphicsProgram.hpp>
#include <panda/resources/Buffer.hpp>
#include <panda/resources/Mesh.hpp>
#include <panda/resources/OffscreenTarget.hpp>
#include <panda/resources/Texture.hpp>
#include <utility>

namespace
{
template <typename Handle>
class ResourceHandleTest : public testing::Test
{
};

using ResourceHandleTypes = testing::Types<panda::Mesh,
                                           panda::Texture,
                                           panda::Buffer,
                                           panda::OffscreenTarget,
                                           panda::GraphicsProgram,
                                           panda::ComputeProgram>;

TYPED_TEST_SUITE(ResourceHandleTest, ResourceHandleTypes);
}

TYPED_TEST(ResourceHandleTest, EmptyHandlesCompareAndHashConsistently)
{
    using Handle = TypeParam;
    auto empty = Handle {};
    const auto another = Handle {};
    EXPECT_FALSE(empty.isValid());
    EXPECT_EQ(empty, another);
    EXPECT_EQ(std::hash<Handle> {}(empty), std::hash<Handle> {}(another));

    auto moved = std::move(empty);
    // Empty handles deliberately support queries after a move.
    // NOLINTNEXTLINE(bugprone-use-after-move,clang-analyzer-cplusplus.Move,hicpp-invalid-access-moved)
    EXPECT_FALSE(empty.isValid());
    EXPECT_EQ(moved, another);
    EXPECT_EQ(std::hash<Handle> {}(moved), std::hash<Handle> {}(another));
    moved = Handle {};
    EXPECT_EQ(moved, another);
    EXPECT_EQ(std::hash<Handle> {}(moved), std::hash<Handle> {}(another));
}
