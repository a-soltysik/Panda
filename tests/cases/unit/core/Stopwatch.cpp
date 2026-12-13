#include <gtest/gtest.h>

#include <chrono>
#include <panda/Stopwatch.hpp>

TEST(Stopwatch, MeasuresElapsedTimeFromItsLastStart)
{
    auto stopwatch = panda::Stopwatch {};
    stopwatch.start();
    const auto first = stopwatch.elapsed();
    const auto second = stopwatch.elapsed();
    EXPECT_GE(first, std::chrono::steady_clock::duration::zero());
    EXPECT_GE(second, first);
    EXPECT_GE(stopwatch.elapsedAs<std::chrono::nanoseconds>(), std::chrono::nanoseconds::zero());
    EXPECT_GE(stopwatch.deltaSeconds(), 0.0F);
}
