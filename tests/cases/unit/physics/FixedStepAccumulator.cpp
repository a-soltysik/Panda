#include <gtest/gtest.h>

#include <cstddef>
#include <expected>
#include <limits>
#include <panda/base/Error.hpp>
#include <panda/physics/FixedStepAccumulator.hpp>
#include <utility>

TEST(FixedStepAccumulator, RunsOnlyCompleteStepsAndRetainsTheFractionalRemainder)
{
    auto accumulator = panda::physics::FixedStepAccumulator::create(0.125F);
    ASSERT_TRUE(accumulator);
    auto completedSteps = std::size_t {};
    const auto step = [&completedSteps]() -> panda::Result<void> {
        ++completedSteps;
        return {};
    };

    EXPECT_EQ(*accumulator->advance(0.0625F, step), 0U);
    EXPECT_EQ(*accumulator->advance(0.0625F, step), 1U);
    EXPECT_EQ(*accumulator->advance(0.125F, step), 1U);
    EXPECT_EQ(completedSteps, 2U);
}

TEST(FixedStepAccumulator, LimitsWorkPerUpdateWithoutDroppingBacklog)
{
    auto accumulator = panda::physics::FixedStepAccumulator::create(0.125F, 2);
    ASSERT_TRUE(accumulator);
    auto completedSteps = std::size_t {};
    const auto step = [&completedSteps]() -> panda::Result<void> {
        ++completedSteps;
        return {};
    };

    EXPECT_EQ(*accumulator->advance(0.6875F, step), 2U);
    EXPECT_EQ(*accumulator->advance(0.0F, step), 2U);
    EXPECT_EQ(*accumulator->advance(0.0F, step), 1U);
    EXPECT_EQ(completedSteps, 5U);
}

TEST(FixedStepAccumulator, PreservesTheFailedTickAndRejectsInvalidInputs)
{
    auto accumulator = panda::physics::FixedStepAccumulator::create(0.125F);
    ASSERT_TRUE(accumulator);
    auto failed = true;
    const auto step = [&failed]() -> panda::Result<void> {
        if (std::exchange(failed, false))
        {
            return std::unexpected(panda::makeError(panda::ErrorCode::BackendFailure, "Expected test failure"));
        }
        return {};
    };

    const auto firstAttempt = accumulator->advance(0.125F, step);
    ASSERT_FALSE(firstAttempt);
    EXPECT_EQ(firstAttempt.error().code, panda::ErrorCode::BackendFailure);
    EXPECT_EQ(*accumulator->advance(0.0F, step), 1U);
    EXPECT_FALSE(accumulator->advance(-0.125F, step));
    EXPECT_FALSE(accumulator->advance(std::numeric_limits<float>::quiet_NaN(), step));
    EXPECT_FALSE(accumulator->advance(std::numeric_limits<float>::infinity(), step));
    EXPECT_FALSE(accumulator->advance(0.0F, {}));
}

TEST(FixedStepAccumulator, RejectsInvalidConfiguration)
{
    EXPECT_FALSE(panda::physics::FixedStepAccumulator::create(0.0F));
    EXPECT_FALSE(panda::physics::FixedStepAccumulator::create(0.1F, 0));
}
