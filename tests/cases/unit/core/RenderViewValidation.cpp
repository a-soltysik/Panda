// clang-format off
#include "VulkanHpp.hpp" // IWYU pragma: keep
// clang-format on

#include "renderer/RenderViewValidation.hpp"

#include <gtest/gtest.h>

#include <cstddef>
#include <glm/ext/matrix_float4x4.hpp>
#include <glm/ext/vector_float3.hpp>
#include <glm/ext/vector_float4.hpp>
#include <limits>
#include <panda/base/Error.hpp>
#include <panda/math/Projection.hpp>
#include <panda/rendering/RenderView.hpp>
#include <panda/rendering/ShaderResources.hpp>
#include <string>

namespace
{
using panda::ErrorCode;
using panda::RenderView;
using panda::core::vulkan::renderer::validateRenderViewData;

struct NegativeColorChannel
{
    const char* name;
    glm::vec4 value;
};

class NegativeTintChannelTest : public testing::TestWithParam<NegativeColorChannel>
{
};

class NegativeMaterialColorChannelTest : public testing::TestWithParam<NegativeColorChannel>
{
};
}

TEST(RenderViewValidation, AcceptsEmptyBackgroundView)
{
    EXPECT_TRUE(validateRenderViewData(RenderView {}));
}

TEST(RenderViewValidation, RejectsInvalidAmbientAndBackgroundSettings)
{
    auto view = RenderView {};
    view.ambientColor.x = -1.0F;
    EXPECT_EQ(validateRenderViewData(view).error().code, ErrorCode::InvalidArgument);

    view = RenderView {};
    view.ambientColor.y = std::numeric_limits<float>::quiet_NaN();
    EXPECT_EQ(validateRenderViewData(view).error().code, ErrorCode::InvalidArgument);

    view = RenderView {};
    view.ambientIntensity = -1.0F;
    EXPECT_EQ(validateRenderViewData(view).error().code, ErrorCode::InvalidArgument);

    view = RenderView {};
    view.ambientIntensity = std::numeric_limits<float>::infinity();
    EXPECT_EQ(validateRenderViewData(view).error().code, ErrorCode::InvalidArgument);

    view = RenderView {};
    view.environmentIntensity = -1.0F;
    EXPECT_EQ(validateRenderViewData(view).error().code, ErrorCode::InvalidArgument);

    view = RenderView {};
    view.environmentIntensity = std::numeric_limits<float>::quiet_NaN();
    EXPECT_EQ(validateRenderViewData(view).error().code, ErrorCode::InvalidArgument);

    view = RenderView {};
    view.backgroundColor.z = -1.0F;
    EXPECT_EQ(validateRenderViewData(view).error().code, ErrorCode::InvalidArgument);

    view = RenderView {};
    view.backgroundColor.z = std::numeric_limits<float>::quiet_NaN();
    EXPECT_EQ(validateRenderViewData(view).error().code, ErrorCode::InvalidArgument);
}

TEST(RenderViewValidation, RejectsNonFiniteCameraAndZeroDirection)
{
    auto view = RenderView {};
    view.camera.position.x = std::numeric_limits<float>::infinity();
    EXPECT_EQ(validateRenderViewData(view).error().code, ErrorCode::InvalidArgument);

    view = RenderView {};
    view.camera.viewProjection[0][0] = std::numeric_limits<float>::quiet_NaN();
    EXPECT_EQ(validateRenderViewData(view).error().code, ErrorCode::InvalidArgument);

    view = RenderView {};
    view.camera.viewProjection = glm::mat4 {0.0F};
    EXPECT_EQ(validateRenderViewData(view).error().code, ErrorCode::InvalidArgument);

    view = RenderView {};
    view.lights.emplace_back(panda::DirectionalLight {.direction = {}, .settings = {.shadow = {}}});
    EXPECT_EQ(validateRenderViewData(view).error().code, ErrorCode::InvalidArgument);
}

TEST(RenderViewValidation, RejectsInvalidDirectionalLight)
{
    auto view = RenderView {};
    view.lights.emplace_back(panda::DirectionalLight {.direction = glm::vec3 {std::numeric_limits<float>::max()},
                                                      .settings = {.shadow = {}}});
    EXPECT_EQ(validateRenderViewData(view).error().code, ErrorCode::InvalidArgument);

    view = RenderView {};
    view.lights.clear();
    view.lights.emplace_back(panda::DirectionalLight {
        .direction = {std::numeric_limits<float>::infinity(), 0.0F, 0.0F},
        .settings = {.shadow = {}}
    });
    EXPECT_EQ(validateRenderViewData(view).error().code, ErrorCode::InvalidArgument);

    view = RenderView {};
    view.lights.clear();
    view.lights.emplace_back(panda::DirectionalLight {
        .settings = {.color = {std::numeric_limits<float>::quiet_NaN(), 1.0F, 1.0F}, .shadow = {}}
    });
    EXPECT_EQ(validateRenderViewData(view).error().code, ErrorCode::InvalidArgument);

    view = RenderView {};
    view.lights.clear();
    view.lights.emplace_back(panda::DirectionalLight {
        .settings = {.intensity = -1.0F, .shadow = {}}
    });
    EXPECT_EQ(validateRenderViewData(view).error().code, ErrorCode::InvalidArgument);

    view = RenderView {};
    view.lights.clear();
    view.lights.emplace_back(panda::DirectionalLight {
        .settings = {.color = {1.0F, -1.0F, 1.0F}, .shadow = {}}
    });
    EXPECT_EQ(validateRenderViewData(view).error().code, ErrorCode::InvalidArgument);

    view = RenderView {};
    view.lights.clear();
    view.lights.emplace_back(panda::DirectionalLight {
        .direction = {},
        .settings = {.color = {1.0F, 1.0F, 1.0F}, .intensity = 1.0F, .shadow = {}}
    });
    EXPECT_EQ(validateRenderViewData(view).error().code, ErrorCode::InvalidArgument);
}

TEST(RenderViewValidation, ValidatesPointAndSpotLights)
{
    auto view = RenderView {};
    view.lights.emplace_back(panda::PointLight {
        .position = {1.0F, 2.0F, 3.0F},
        .settings = {.rangeMeters = 8.0F, .shadow = {}}
    });
    EXPECT_TRUE(validateRenderViewData(view));

    std::get<panda::PointLight>(view.lights.back()).settings.rangeMeters = 0.0F;
    EXPECT_EQ(validateRenderViewData(view).error().code, ErrorCode::InvalidArgument);
    std::get<panda::PointLight>(view.lights.back()).settings.rangeMeters = 8.0F;
    std::get<panda::PointLight>(view.lights.back()).position.x = std::numeric_limits<float>::infinity();
    EXPECT_EQ(validateRenderViewData(view).error().code, ErrorCode::InvalidArgument);

    view.lights.clear();
    view.lights.emplace_back(panda::SpotLight {
        .position = {0.0F, 2.0F, 0.0F},
        .settings = {.rangeMeters = 10.0F, .shadow = {}}
    });
    EXPECT_TRUE(validateRenderViewData(view));
    std::get<panda::SpotLight>(view.lights.back()).settings.innerConeAngleRadians =
        std::get<panda::SpotLight>(view.lights.back()).settings.outerConeAngleRadians;
    EXPECT_EQ(validateRenderViewData(view).error().code, ErrorCode::InvalidArgument);
}

TEST(RenderViewValidation, RejectsInvalidShadowSettingsAtTheRenderBoundary)
{
    auto view = RenderView {};
    view.lights.emplace_back(
        panda::DirectionalLight {.settings = {.shadow = panda::ShadowSettings {.resolution = 768U}}});
    EXPECT_EQ(validateRenderViewData(view).error().code, ErrorCode::InvalidArgument);

    view.lights.clear();
    view.lights.emplace_back(
        panda::DirectionalLight {.settings = {.shadow = panda::ShadowSettings {.resolution = {}, .depthBias = -0.1F}}});
    EXPECT_EQ(validateRenderViewData(view).error().code, ErrorCode::InvalidArgument);

    view.lights.clear();
    view.lights.emplace_back(panda::DirectionalLight {
        .settings = {.shadow = panda::ShadowSettings {}, .shadowCoverageMeters = 0.0F}
    });
    EXPECT_EQ(validateRenderViewData(view).error().code, ErrorCode::InvalidArgument);
}

TEST(RenderViewValidation, EnforcesTheConfiguredLightBudget)
{
    auto view = RenderView {};
    view.meshes.emplace_back();
    view.lights.resize(65);

    EXPECT_TRUE(panda::core::vulkan::renderer::validateRenderViewLightCount(view, 65));
    const auto exhausted = panda::core::vulkan::renderer::validateRenderViewLightCount(view, 64);
    ASSERT_FALSE(exhausted);
    EXPECT_EQ(exhausted.error().code, ErrorCode::ResourceExhausted);
    EXPECT_EQ(panda::core::vulkan::renderer::validateRenderViewLightCount(view, 0).error().code,
              ErrorCode::ResourceExhausted);
    view.lights.clear();
    EXPECT_TRUE(panda::core::vulkan::renderer::validateRenderViewLightCount(view, 0));
}

TEST(RenderViewValidation, AcceptsLargeOrthographicProjection)
{
    const auto projection = panda::createOrthographicProjection(1000.0F, 1.0F, 0.1F, 1000.0F);
    ASSERT_TRUE(projection);
    auto view = RenderView {};
    view.camera.viewProjection = *projection;
    EXPECT_TRUE(validateRenderViewData(view));
}

TEST(RenderViewValidation, RejectsSingularModel)
{
    auto view = RenderView {};
    view.meshes.push_back(
        {.mesh = {}, .instances = {panda::DrawInstance {.modelMatrix = glm::mat4 {0.0F}}}, .shaderResources = {}});
    EXPECT_EQ(validateRenderViewData(view).error().code, ErrorCode::InvalidArgument);
}

TEST_P(NegativeTintChannelTest, RejectsNegativeChannel)
{
    auto view = RenderView {};
    view.meshes.push_back({});
    view.meshes.back().instances.front().tint = GetParam().value;
    EXPECT_EQ(validateRenderViewData(view).error().code, ErrorCode::InvalidArgument);
}

INSTANTIATE_TEST_SUITE_P(Channels,
                         NegativeTintChannelTest,
                         testing::Values(
                             NegativeColorChannel {
                                 .name = "Red", .value = {-1.0F, 1.0F, 1.0F, 1.0F}
},
                             NegativeColorChannel {.name = "Green", .value = {1.0F, -1.0F, 1.0F, 1.0F}},
                             NegativeColorChannel {.name = "Blue", .value = {1.0F, 1.0F, -1.0F, 1.0F}},
                             NegativeColorChannel {.name = "Alpha", .value = {1.0F, 1.0F, 1.0F, -1.0F}}),
                         [](const testing::TestParamInfo<NegativeColorChannel>& testInfo) {
                             return std::string {testInfo.param.name};
                         });

TEST(RenderViewValidation, RejectsNonFiniteTint)
{
    auto view = RenderView {};
    view.meshes.push_back({});
    auto& tint = view.meshes.back().instances.front().tint;
    tint.r = std::numeric_limits<float>::infinity();
    EXPECT_EQ(validateRenderViewData(view).error().code, ErrorCode::InvalidArgument);
}

TEST(RenderViewValidation, RejectsInvalidProceduralTransformsAndTints)
{
    auto view = RenderView {};
    view.proceduralDraws.emplace_back();
    view.proceduralDraws.front().modelMatrix = glm::mat4 {0.0F};
    EXPECT_EQ(validateRenderViewData(view).error().code, ErrorCode::InvalidArgument);

    view.proceduralDraws.front().modelMatrix = glm::mat4 {1.0F};
    view.proceduralDraws.front().tint.r = -1.0F;
    EXPECT_EQ(validateRenderViewData(view).error().code, ErrorCode::InvalidArgument);
}

TEST(RenderViewValidation, RejectsNonAffineAndNonInvertibleModels)
{
    auto view = RenderView {};
    auto model = glm::mat4 {1.0F};
    model[0][3] = 1.0F;
    view.meshes.push_back(
        {.mesh = {}, .instances = {panda::DrawInstance {.modelMatrix = model}}, .shaderResources = {}});
    EXPECT_EQ(validateRenderViewData(view).error().code, ErrorCode::InvalidArgument);

    view.meshes.clear();
    model = glm::mat4 {1.0F};
    model[0][0] = 1.0e-40F;
    view.meshes.push_back(
        {.mesh = {}, .instances = {panda::DrawInstance {.modelMatrix = model}}, .shaderResources = {}});
    EXPECT_EQ(validateRenderViewData(view).error().code, ErrorCode::InvalidArgument);
}

TEST(RenderViewValidation, AllowsEmptyInstancesAndRequiresOneWindingPerDraw)
{
    auto view = RenderView {};
    view.meshes.emplace_back();
    view.meshes.front().instances.clear();
    EXPECT_TRUE(validateRenderViewData(view));

    view.meshes.front().instances = {panda::DrawInstance {}};
    EXPECT_TRUE(validateRenderViewData(view));

    view.meshes.front().instances = {panda::DrawInstance {}, panda::DrawInstance {}};
    view.meshes.front().instances.back().modelMatrix[0][0] = -1.0F;
    EXPECT_EQ(validateRenderViewData(view).error().code, ErrorCode::InvalidArgument);

    view.meshes.front().instances.front().modelMatrix[0][0] = -1.0F;
    EXPECT_TRUE(validateRenderViewData(view));
    view.meshes.front().instances.back().tint.r = -1.0F;
    EXPECT_FALSE(validateRenderViewData(view));
}

TEST(RenderViewValidation, RejectsNonFiniteMaterialValuesAndUnknownModel)
{
    auto view = RenderView {};
    view.meshes.push_back({});
    view.meshes.back().material.metallic = std::numeric_limits<float>::quiet_NaN();
    EXPECT_EQ(validateRenderViewData(view).error().code, ErrorCode::InvalidArgument);

    view.meshes.back().material.metallic = 0.0F;
    view.meshes.back().material.normalScale = std::numeric_limits<float>::quiet_NaN();
    EXPECT_EQ(validateRenderViewData(view).error().code, ErrorCode::InvalidArgument);

    view.meshes.back().material.normalScale = 1.0F;
    view.meshes.back().material.baseColor.g = std::numeric_limits<float>::infinity();
    EXPECT_EQ(validateRenderViewData(view).error().code, ErrorCode::InvalidArgument);

    view.meshes.back().material.baseColor = glm::vec4 {1.0F};
    // Exercise rejection of an out-of-range enum supplied by malformed application data.
    // NOLINTNEXTLINE(clang-analyzer-optin.core.EnumCastOutOfRange)
    view.meshes.back().material.model = static_cast<panda::MaterialModel>(255);
    EXPECT_EQ(validateRenderViewData(view).error().code, ErrorCode::InvalidArgument);

    view.meshes.back().material.model = panda::MaterialModel::Lit;
    view.meshes.back().material.normalScale = -3.0F;
    EXPECT_TRUE(validateRenderViewData(view));
    view.meshes.back().material.normalScale = 1.0F;
    view.meshes.back().material.occlusionStrength = -3.0F;
    EXPECT_TRUE(validateRenderViewData(view));
    view.meshes.back().material.occlusionStrength = std::numeric_limits<float>::quiet_NaN();
    EXPECT_EQ(validateRenderViewData(view).error().code, ErrorCode::InvalidArgument);
    view.meshes.back().material.occlusionStrength = 1.0F;
    view.meshes.back().material.renderFace = panda::RenderFace::Both;
    EXPECT_TRUE(validateRenderViewData(view));

    // Exercise rejection of an out-of-range enum supplied by malformed application data.
    // NOLINTNEXTLINE(clang-analyzer-optin.core.EnumCastOutOfRange)
    view.meshes.back().material.renderFace = static_cast<panda::RenderFace>(255);
    EXPECT_EQ(validateRenderViewData(view).error().code, ErrorCode::InvalidArgument);
}

TEST_P(NegativeMaterialColorChannelTest, RejectsNegativeChannel)
{
    auto view = RenderView {};
    view.meshes.push_back({});
    view.meshes.back().material.baseColor = GetParam().value;
    EXPECT_EQ(validateRenderViewData(view).error().code, ErrorCode::InvalidArgument);
}

INSTANTIATE_TEST_SUITE_P(Channels,
                         NegativeMaterialColorChannelTest,
                         testing::Values(
                             NegativeColorChannel {
                                 .name = "Red", .value = {-1.0F, 1.0F, 1.0F, 1.0F}
},
                             NegativeColorChannel {.name = "Green", .value = {1.0F, -1.0F, 1.0F, 1.0F}},
                             NegativeColorChannel {.name = "Blue", .value = {1.0F, 1.0F, -1.0F, 1.0F}},
                             NegativeColorChannel {.name = "Alpha", .value = {1.0F, 1.0F, 1.0F, -1.0F}}),
                         [](const testing::TestParamInfo<NegativeColorChannel>& testInfo) {
                             return std::string {testInfo.param.name};
                         });

TEST(RenderViewValidation, RejectsNonFiniteRoughness)
{
    auto view = RenderView {};
    view.meshes.push_back({});
    view.meshes.back().material.roughness = std::numeric_limits<float>::infinity();
    EXPECT_EQ(validateRenderViewData(view).error().code, ErrorCode::InvalidArgument);
}

TEST(RenderViewValidation, ValidatesAlphaModeAndCutoff)
{
    auto view = RenderView {};
    view.meshes.push_back({});
    auto& material = view.meshes.back().material;
    EXPECT_TRUE(validateRenderViewData(view));

    material.alphaMode = panda::AlphaMode::Mask;
    material.alphaCutoff = 0.0F;
    EXPECT_TRUE(validateRenderViewData(view));
    material.alphaMode = panda::AlphaMode::Blend;
    EXPECT_TRUE(validateRenderViewData(view));

    material.alphaMode = panda::AlphaMode::Mask;
    material.alphaCutoff = 1.0F;
    EXPECT_TRUE(validateRenderViewData(view));

    material.alphaCutoff = -0.01F;
    EXPECT_EQ(validateRenderViewData(view).error().code, ErrorCode::InvalidArgument);
    material.alphaCutoff = 1.01F;
    EXPECT_EQ(validateRenderViewData(view).error().code, ErrorCode::InvalidArgument);
    material.alphaCutoff = std::numeric_limits<float>::quiet_NaN();
    EXPECT_EQ(validateRenderViewData(view).error().code, ErrorCode::InvalidArgument);
    material.alphaCutoff = std::numeric_limits<float>::infinity();
    EXPECT_EQ(validateRenderViewData(view).error().code, ErrorCode::InvalidArgument);

    // Exercise rejection of an out-of-range enum supplied by malformed application data.
    // NOLINTNEXTLINE(clang-analyzer-optin.core.EnumCastOutOfRange)
    material.alphaMode = static_cast<panda::AlphaMode>(255);
    EXPECT_EQ(validateRenderViewData(view).error().code, ErrorCode::InvalidArgument);
}

TEST(Material, InstancingHashMatchesCompatibilityState)
{
    auto first = panda::Material {};
    auto second = first;
    first.shaderResources =
        panda::ShaderResources {{{.name = "first", .resource = panda::ShaderUniformBlock {.bytes = {std::byte {1}}}}}};
    second.shaderResources =
        panda::ShaderResources {{{.name = "second", .resource = panda::ShaderUniformBlock {.bytes = {std::byte {2}}}}}};

    EXPECT_TRUE(first.isCompatibleForInstancing(second));
    EXPECT_EQ(first.hashForInstancing(), second.hashForInstancing());

    second.baseColor.r = 0.5F;
    EXPECT_FALSE(first.isCompatibleForInstancing(second));
}
