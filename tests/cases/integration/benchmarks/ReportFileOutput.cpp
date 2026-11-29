#include <gtest/gtest.h>

#ifdef __linux__
#    include <panda_bench/Report.hpp>
#    include <string>
#endif

TEST(BenchmarkReport, ReportsBufferedWriteFailureWhenClosingOutput)
{
#ifdef __linux__
    const auto result = panda_bench::writeReport("/dev/full", panda_bench::Report {});

    ASSERT_FALSE(result);
    EXPECT_NE(result.error().find("Could not write benchmark report"), std::string::npos);
#else
    GTEST_SKIP() << "The buffered write failure device is Linux-specific";
#endif
}
