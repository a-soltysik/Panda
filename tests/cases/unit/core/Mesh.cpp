#include <gtest/gtest.h>

#include <panda/resources/Mesh.hpp>
#include <utility>

TEST(Mesh, EmptyHandleReportsNoStorage)
{
    const auto mesh = panda::resources::Mesh {};

    EXPECT_FALSE(mesh.isValid());
    EXPECT_EQ(mesh.getId(), 0U);
    EXPECT_EQ(mesh.getVertexCount(), 0);
    EXPECT_EQ(mesh.getVertexStrideBytes(), 0);
    EXPECT_TRUE(mesh.getVertexAttributes().empty());
    EXPECT_EQ(mesh.getVertexSizeBytes(), 0);
    EXPECT_EQ(mesh.getIndexCount(), 0);
    EXPECT_FALSE(mesh.getIndexType());
    EXPECT_EQ(mesh.getIndexSizeBytes(), 0);
}

TEST(Mesh, CopyAndMoveOperationsPreserveEmptyHandleSemantics)
{
    auto original = panda::resources::Mesh {};
    auto copied = original;
    auto copyAssigned = panda::resources::Mesh {};
    copyAssigned = original;
    auto moved = std::move(copied);
    auto moveAssigned = panda::resources::Mesh {};
    moveAssigned = std::move(copyAssigned);

    EXPECT_FALSE(original.isValid());
    EXPECT_FALSE(moved.isValid());
    EXPECT_FALSE(moveAssigned.isValid());
    // The public handle explicitly supports observing its moved-from state.
    // NOLINTNEXTLINE(bugprone-use-after-move,clang-analyzer-cplusplus.Move,hicpp-invalid-access-moved)
    EXPECT_FALSE(copied.isValid());
    // NOLINTNEXTLINE(bugprone-use-after-move,clang-analyzer-cplusplus.Move,hicpp-invalid-access-moved)
    EXPECT_FALSE(copyAssigned.isValid());
}
