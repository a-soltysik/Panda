#include <gtest/gtest.h>

#include <panda/Engine.hpp>
#include <type_traits>

TEST(EngineFeatures, PartialAggregateInitializationDefaultsOptionalFacilitiesToUnavailable)
{
    static_assert(std::is_aggregate_v<panda::EngineFeatures>);
    const panda::EngineFeatures features {.windowRenderingEnabled = true};

    EXPECT_TRUE(features.windowRenderingEnabled);
    EXPECT_FALSE(features.imguiEnabled);
    EXPECT_FALSE(features.validationEnabled);
    EXPECT_FALSE(features.performance.hasGpuTimestampQueries);
    EXPECT_FALSE(features.performance.isGpuTimestampSamplingEnabled);
    EXPECT_FALSE(features.externalMemoryExportEnabled);
    EXPECT_FALSE(features.externalSemaphoreExportEnabled);
}
