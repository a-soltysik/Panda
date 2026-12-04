#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <glm/ext/matrix_float3x4.hpp>
#include <glm/ext/matrix_float4x4.hpp>
#include <glm/ext/vector_float2.hpp>
#include <glm/ext/vector_float4.hpp>
#include <glm/ext/vector_uint4.hpp>
#include <limits>
#include <panda/geometry/VertexLayout.hpp>
#include <panda/resources/Mesh.hpp>

#include "ShaderInterface.inc"

namespace panda::core::vulkan::renderer
{
// These literals pin the host structures to the shader ABI.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
struct alignas(16) FrameUniform
{
    glm::mat4 viewProjection;
    glm::vec4 cameraPosition;
    glm::vec4 ambient;
    glm::uvec4 lightInfo;
    glm::mat4 inverseViewProjection;
    glm::vec4 environment;
};

struct alignas(16) LightRecord
{
    glm::vec4 positionRange;
    glm::vec4 directionOuterConeCos;
    glm::vec4 colorIntensity;
    float innerConeCos {};
    std::uint32_t type {};
    std::uint32_t shadowViewIndex {std::numeric_limits<std::uint32_t>::max()};
    std::uint32_t shadowViewCount {};
};

struct alignas(16) ShadowRecord
{
    glm::mat4 viewProjection {1.0F};
    glm::vec4 atlasScaleBias;
    glm::vec4 shadowParameters;
};

enum class ShaderLightType : std::uint8_t
{
    Directional = PANDA_LIGHT_TYPE_DIRECTIONAL,
    Point = PANDA_LIGHT_TYPE_POINT,
    Spot = PANDA_LIGHT_TYPE_SPOT
};

struct alignas(16) DrawConstants
{
    glm::mat4 modelMatrix;
    glm::mat3x4 normalColumns;
    glm::vec4 tint;
};

struct alignas(16) MeshInstanceData
{
    glm::mat4 modelMatrix;
    glm::mat3x4 normalColumns;
    glm::vec4 tint;
    std::uint32_t materialIndex {};
    std::array<std::uint32_t, 3> padding {};
};

struct alignas(16) MaterialRecord
{
    float metallic {};
    float roughness {};
    std::uint32_t isLit {};
    std::uint32_t renderFace {};
    float alphaCutoff {};
    std::uint32_t hasBaseColorTexture {};
    std::uint32_t hasMetallicRoughnessTexture {};
    std::uint32_t hasEmissiveTexture {};
    glm::vec4 emissiveAndNormalScale {};
    std::uint32_t hasOcclusionTexture {};
    float occlusionStrength {1.0F};
    std::uint32_t depthTest {};
    std::uint32_t padding {};
};

static_assert(sizeof(FrameUniform) == 192);
static_assert(sizeof(glm::vec4) == 16);
static_assert(offsetof(FrameUniform, cameraPosition) == 64);
static_assert(offsetof(FrameUniform, ambient) == 80);
static_assert(offsetof(FrameUniform, lightInfo) == 96);
static_assert(offsetof(FrameUniform, inverseViewProjection) == 112);
static_assert(offsetof(FrameUniform, environment) == 176);
static_assert(sizeof(LightRecord) == 64);
static_assert(offsetof(LightRecord, positionRange) == 0);
static_assert(offsetof(LightRecord, directionOuterConeCos) == 16);
static_assert(offsetof(LightRecord, colorIntensity) == 32);
static_assert(offsetof(LightRecord, innerConeCos) == 48);
static_assert(offsetof(LightRecord, type) == 52);
static_assert(offsetof(LightRecord, shadowViewIndex) == 56);
static_assert(offsetof(LightRecord, shadowViewCount) == 60);
static_assert(sizeof(ShadowRecord) == 96);
static_assert(offsetof(ShadowRecord, atlasScaleBias) == 64);
static_assert(offsetof(ShadowRecord, shadowParameters) == 80);
static_assert(static_cast<std::uint32_t>(ShaderLightType::Directional) == PANDA_LIGHT_TYPE_DIRECTIONAL);
static_assert(static_cast<std::uint32_t>(ShaderLightType::Point) == PANDA_LIGHT_TYPE_POINT);
static_assert(static_cast<std::uint32_t>(ShaderLightType::Spot) == PANDA_LIGHT_TYPE_SPOT);
static_assert(sizeof(DrawConstants) == 128);
static_assert(offsetof(DrawConstants, normalColumns) == 64);
static_assert(offsetof(DrawConstants, tint) == 112);
static_assert(sizeof(MeshInstanceData) == 144);
static_assert(offsetof(MeshInstanceData, normalColumns) == 64);
static_assert(offsetof(MeshInstanceData, tint) == 112);
static_assert(offsetof(MeshInstanceData, materialIndex) == 128);
static_assert(offsetof(MaterialRecord, metallic) == 0);
static_assert(offsetof(MaterialRecord, roughness) == 4);
static_assert(offsetof(MaterialRecord, isLit) == 8);
static_assert(offsetof(MaterialRecord, renderFace) == 12);
static_assert(sizeof(MaterialRecord) == 64);
static_assert(offsetof(MaterialRecord, alphaCutoff) == 16);
static_assert(offsetof(MaterialRecord, hasBaseColorTexture) == 20);
static_assert(offsetof(MaterialRecord, hasMetallicRoughnessTexture) == 24);
static_assert(offsetof(MaterialRecord, hasEmissiveTexture) == 28);
static_assert(offsetof(MaterialRecord, emissiveAndNormalScale) == 32);
static_assert(offsetof(MaterialRecord, hasOcclusionTexture) == 48);
static_assert(offsetof(MaterialRecord, occlusionStrength) == 52);
static_assert(offsetof(MaterialRecord, depthTest) == 56);
static_assert(offsetof(MaterialRecord, padding) == 60);
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
}
