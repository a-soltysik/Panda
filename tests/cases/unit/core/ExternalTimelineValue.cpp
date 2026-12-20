#include <gtest/gtest.h>

#include <cstdint>
#include <panda/interop/ExternalTimelineValue.hpp>
#include <type_traits>

static_assert(!std::is_convertible_v<std::uint64_t, panda::interop::ExternalTimelineValue>);
static_assert(!std::is_convertible_v<panda::interop::ExternalTimelineValue, std::uint64_t>);

TEST(ExternalTimelineValueTest, PreservesValue)
{
    const auto value = panda::interop::ExternalTimelineValue {42};

    EXPECT_EQ(value.getValue(), 42U);
}
