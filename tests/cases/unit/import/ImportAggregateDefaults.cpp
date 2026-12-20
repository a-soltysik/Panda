#include <gtest/gtest.h>

#include <panda/import/Import.hpp>
#include <type_traits>

TEST(ImportAggregateDefaults, NodeAndMeshOmitOptionalData)
{
    static_assert(std::is_aggregate_v<panda::import::ImportedNode>);
    static_assert(std::is_aggregate_v<panda::import::ImportedMesh>);

    const auto node = panda::import::ImportedNode {.localTransform = {}};
    EXPECT_TRUE(node.name.empty());
    EXPECT_TRUE(node.meshSelectors.empty());
    EXPECT_TRUE(node.children.empty());

    const auto mesh = panda::import::ImportedMesh {.selector = "mesh", .mesh = {}};
    EXPECT_TRUE(mesh.materialSelector.empty());
    EXPECT_FALSE(mesh.cpuGeometry.has_value());

    const auto warning =
        panda::import::ImportWarning {.code = panda::import::ImportWarningCode::UnsupportedMaterialFeature,
                                      .message = "unsupported material feature"};
    EXPECT_TRUE(warning.selector.empty());
}
