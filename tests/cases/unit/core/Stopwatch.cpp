#include <gtest/gtest.h>

#include <chrono>
#include <panda/Stopwatch.hpp>

TEST(Stopwatch, MeasuresElapsedTimeFromItsLastStart)
{
    auto stopwatch = panda::Stopwatch {};
    stopwatch.start();
    const auto first = stopwatch.getElapsed();
    const auto second = stopwatch.getElapsed();
    EXPECT_GE(first, std::chrono::steady_clock::duration::zero());
    EXPECT_GE(second, first);
    EXPECT_GE(stopwatch.getElapsedAs<std::chrono::nanoseconds>(), std::chrono::nanoseconds::zero());
    EXPECT_GE(stopwatch.takeDeltaSeconds(), 0.0F);
}
