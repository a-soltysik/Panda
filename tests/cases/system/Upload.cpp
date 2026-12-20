// clang-format off
#include "VulkanHpp.hpp" // IWYU pragma: keep
// clang-format on

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <panda/Engine.hpp>
#include <panda/Error.hpp>
#include <panda/diagnostics/Assert.hpp>
#include <panda/resources/Buffer.hpp>
#include <panda/submission/CompletionPoint.hpp>
#include <panda/submission/UploadBatch.hpp>
#include <span>
#include <utility>
#include <vector>

#include "LogCapture.hpp"
#include "VulkanBufferReadback.hpp"
#include "resources/BufferResource.hpp"

namespace
{
class UploadSystem : public testing::Test
{
protected:
    void SetUp() override
    {
        auto created = panda::Engine::create({.applicationName = "Panda upload smoke", .enableValidation = true});
        if (!created && created.error().code == panda::ErrorCode::Unsupported)
        {
            GTEST_SKIP() << created.error().message;
        }
        ASSERT_TRUE(created) << created.error().message;
        context.emplace(std::move(*created));
    }

    void TearDown() override
    {
        context.reset();
        panda::test::expectNoLogErrors(records);
    }

    auto makeDestination() -> panda::resources::Buffer
    {
        auto buffer = activeEngine().getResourceManager().createBuffer(
            {.sizeBytes = 512,
             .usage = ::panda::resources::BufferUsage::TransferDestination |
                      ::panda::resources::BufferUsage::TransferSource});
        return panda::expect(std::move(buffer), "Test upload destination creation failed");
    }

    void finish(panda::submission::CompletionPoint point)
    {
        const auto waited = activeEngine().getSubmissionManager().waitCompletion(point, std::chrono::seconds {10});
        ASSERT_TRUE(waited) << waited.error().message;
        ASSERT_EQ(*waited, panda::submission::WaitStatus::Completed);
        const auto polled = activeEngine().getSubmissionManager().pollCompletion(point);
        ASSERT_TRUE(polled);
        EXPECT_TRUE(*polled);
    }

    static void verifyBytes(const panda::Engine& engine,
                            const panda::resources::Buffer& target,
                            std::uint64_t offset,
                            std::span<const std::byte> expected)
    {
        auto readback = panda::test::VulkanBufferReadback::create(engine, target, offset, expected.size(), 1);
        ASSERT_TRUE(readback) << readback.error().message;
        ASSERT_TRUE((*readback)->submitCopy());
        const auto actual = (*readback)->readBytes();
        ASSERT_TRUE(actual) << actual.error().message;
        EXPECT_TRUE(std::ranges::equal(*actual, expected));
    }

    auto activeEngine() -> panda::Engine&
    {
        return panda::expect(context, "Upload system test has no initialized Engine");
    }

    panda::test::LogRecords records;
    panda::test::ProcessSinkRegistration capture {records};
    std::optional<panda::Engine> context;
};
}

TEST_F(UploadSystem, CopiesByteRangesAndPreservesSnapshotAfterCallerChangesData)
{
    auto target = makeDestination();
    auto batch = activeEngine().getSubmissionManager().createUploadBatch();
    auto bytes = std::vector<std::byte>(257, std::byte {0x5a});
    const auto expected = bytes;
    ASSERT_TRUE(batch.write(target, 3, bytes));
    bytes.assign(bytes.size(), std::byte {0});
    const auto submitted = batch.submit();
    ASSERT_TRUE(submitted) << submitted.error().message;
    EXPECT_FALSE(batch.isValid());
    finish(*submitted);
    verifyBytes(activeEngine(), target, 3, expected);
}

TEST_F(UploadSystem, OverlappingWritesAndLaterBatchesFollowSubmissionOrder)
{
    auto target = makeDestination();
    auto initial = activeEngine().getSubmissionManager().createUploadBatch();
    const auto zeros = std::array<std::byte, 16> {};
    const auto first = std::array {std::byte {1}, std::byte {2}, std::byte {3}, std::byte {4}};
    const auto second = std::array {std::byte {7}, std::byte {8}, std::byte {9}};
    ASSERT_TRUE(initial.write(target, 0, zeros));
    ASSERT_TRUE(initial.write(target, 3, first));
    ASSERT_TRUE(initial.write(target, 5, second));
    const auto initialPoint = initial.submit();
    ASSERT_TRUE(initialPoint);
    auto later = activeEngine().getSubmissionManager().createUploadBatch();
    const auto final = std::array {std::byte {0x42}};
    ASSERT_TRUE(later.write(target, 4, final));
    const auto last = later.submit();
    ASSERT_TRUE(last);
    auto expected = zeros;
    const auto expectedBytes = std::span {expected};
    std::ranges::copy(first, expectedBytes.subspan(3).begin());
    std::ranges::copy(final, expectedBytes.subspan(4).begin());
    std::ranges::copy(second, expectedBytes.subspan(5).begin());
    finish(*last);
    verifyBytes(activeEngine(), target, 0, expected);
}

TEST_F(UploadSystem, SubmittedOwnerSurvivesResetAndIsReleasedAfterCompletion)
{
    auto target = makeDestination();
    const auto weak = std::weak_ptr {panda::detail::BufferResource::getResource(target)};
    auto batch = activeEngine().getSubmissionManager().createUploadBatch();
    const auto bytes = std::array {std::byte {1}, std::byte {2}, std::byte {3}};
    ASSERT_TRUE(batch.write(target, 1, bytes));
    target = panda::resources::Buffer {};
    const auto point = batch.submit();
    ASSERT_TRUE(point);
    EXPECT_FALSE(weak.expired());
    finish(*point);
    EXPECT_TRUE(weak.expired());
}

TEST_F(UploadSystem, DestructionDrainsPendingUploadsAfterApplicationOwnersAreGone)
{
    auto target = makeDestination();
    const auto weak = std::weak_ptr {panda::detail::BufferResource::getResource(target)};
    auto batch = activeEngine().getSubmissionManager().createUploadBatch();
    const auto bytes = std::array {std::byte {1}, std::byte {2}};
    ASSERT_TRUE(batch.write(target, 0, bytes));
    ASSERT_TRUE(batch.submit());
    target = panda::resources::Buffer {};
    EXPECT_FALSE(weak.expired());
    context.reset();
    EXPECT_TRUE(weak.expired());
}

TEST_F(UploadSystem, BatchAndPointRemainUsableAfterMovingEngine)
{
    auto target = makeDestination();
    auto batch = activeEngine().getSubmissionManager().createUploadBatch();
    auto moved = std::move(*context);
    const auto bytes = std::array {std::byte {4}, std::byte {5}, std::byte {6}};
    ASSERT_TRUE(batch.write(target, 3, bytes));
    const auto point = batch.submit();
    ASSERT_TRUE(point);
    const auto waited = moved.getSubmissionManager().waitCompletion(*point, std::chrono::seconds {10});
    ASSERT_TRUE(waited);
    ASSERT_EQ(*waited, panda::submission::WaitStatus::Completed);
    verifyBytes(moved, target, 3, bytes);
    target = panda::resources::Buffer {};
}
