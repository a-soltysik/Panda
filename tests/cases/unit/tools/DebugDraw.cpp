#include <gtest/gtest.h>

#include <panda/tools/debug/Draw.hpp>

TEST(DebugDraw, StartsEmptyAndCanBeReused)
{
    auto draw = panda::tools::debug::Draw {};
    const auto lineStyle = panda::tools::debug::LineStyle {
        .color = {0.2F, 0.4F, 0.6F, 1.0F},
        .thicknessMeters = 0.025F,
        .depthTest = panda::tools::debug::DepthTest::Disabled
    };
    EXPECT_TRUE(draw.empty());
    draw.line({0.0F, 0.0F, 0.0F}, {1.0F, 0.0F, 0.0F}, lineStyle);
    draw.vector({0.0F, 0.0F, 0.0F}, {0.0F, 1.0F, 0.0F}, lineStyle);
    draw.wireSphere({0.0F, 0.0F, 0.0F}, 1.0F, lineStyle);
    draw.point({1.0F, 2.0F, 3.0F});
    EXPECT_FALSE(draw.empty());
    draw.clear();
    EXPECT_TRUE(draw.empty());
}
