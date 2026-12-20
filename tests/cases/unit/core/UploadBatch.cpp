#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <panda/resources/Buffer.hpp>
#include <panda/resources/Mesh.hpp>
#include <panda/submission/UploadBatch.hpp>
#include <tuple>
#include <utility>

TEST(UploadBatchDeathTest, EmptyHandleAllowsOnlyValidityQuery)
{
    auto batch = panda::submission::UploadBatch {};
    const auto target = panda::resources::Buffer {};
    const auto bytes = std::array {std::byte {1}};
    EXPECT_FALSE(batch.isValid());
    EXPECT_DEATH(std::ignore = batch.write(target, 0, bytes), "Cannot use an empty or moved-from UploadBatch");
    EXPECT_DEATH(std::ignore = batch.submit(), "Cannot use an empty or moved-from UploadBatch");
}

TEST(UploadBatchDeathTest, EmptyHandleRejectsTextureWrites)
{
    auto batch = panda::submission::UploadBatch {};
    const auto target = panda::resources::Texture {};
    const auto bytes = std::array {std::byte {1}};
    const auto region = panda::submission::TextureUploadRegion {};

    EXPECT_DEATH(std::ignore = batch.write(target, bytes), "Cannot use an empty or moved-from UploadBatch");
    EXPECT_DEATH(std::ignore = batch.write(target, bytes, region), "Cannot use an empty or moved-from UploadBatch");
    EXPECT_FALSE(batch.isValid());
}

TEST(UploadBatchDeathTest, EmptyHandleRejectsMeshWrite)
{
    auto batch = panda::submission::UploadBatch {};
    const auto target = panda::resources::Mesh {};
    EXPECT_DEATH(std::ignore = batch.write(target, {}, {}), "Cannot use an empty or moved-from UploadBatch");
    EXPECT_FALSE(batch.isValid());
}

TEST(UploadBatchDeathTest, MovingAndReplacingEmptyHandlesPreservesInvalidState)
{
    auto original = panda::submission::UploadBatch {};
    auto moved = std::move(original);
    // The wrapper intentionally supports querying an empty moved-from handle.
    // NOLINTNEXTLINE(bugprone-use-after-move,clang-analyzer-cplusplus.Move,hicpp-invalid-access-moved)
    EXPECT_FALSE(original.isValid());
    EXPECT_FALSE(moved.isValid());
    original = std::move(moved);
    EXPECT_FALSE(original.isValid());
    // The wrapper intentionally supports querying an empty moved-from handle.
    // NOLINTNEXTLINE(bugprone-use-after-move,clang-analyzer-cplusplus.Move,hicpp-invalid-access-moved)
    EXPECT_FALSE(moved.isValid());
    EXPECT_DEATH(std::ignore = original.submit(), "Cannot use an empty or moved-from UploadBatch");
    EXPECT_DEATH(std::ignore = moved.submit(), "Cannot use an empty or moved-from UploadBatch");
}
