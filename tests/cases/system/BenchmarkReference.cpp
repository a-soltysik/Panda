#include <gtest/gtest.h>

#include <chrono>
#include <panda_bench/Arguments.hpp>

#include "SmokeRunBackend.hpp"
#include "VulkanSmokeRunBackend.hpp"

TEST(BenchmarkReferenceSystem, UploadsAndRendersReferenceFixture)
{
    auto options = panda_bench::Options {};
    options.profile = "reference-1080p-v1";
    options.windowWidth = 1920;
    options.windowHeight = 1080;
    auto backend = panda_bench::VulkanSmokeRunBackend {};
    const auto initialized = backend.initialize(options);
    if (!initialized && initialized.error().outcome == "unsupported")
    {
        GTEST_SKIP() << initialized.error().message;
    }
    ASSERT_TRUE(initialized) << initialized.error().message;
    const auto frame = backend.submitFrame();
    ASSERT_TRUE(frame) << frame.error().message;
    EXPECT_EQ(*frame, panda_bench::FrameStatus::Presented);
    const auto completion = backend.waitForLastFrame(std::chrono::seconds {30});
    ASSERT_TRUE(completion) << completion.error().message;
    const auto samples = backend.takeAvailableSamples();
    ASSERT_TRUE(samples) << samples.error().message;
    ASSERT_EQ(samples->size(), 1U);
    EXPECT_TRUE(samples->front().cpuPresentDuration.has_value());
    EXPECT_TRUE(samples->front().cpuFrameSlotWaitDuration.has_value());
    EXPECT_TRUE(samples->front().cpuAcquireDuration.has_value());
    EXPECT_TRUE(samples->front().cpuImageWaitDuration.has_value());
    backend.teardown();
}
