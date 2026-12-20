#pragma once

/// @file
/// Application-owned camera, lighting and mesh draw data.

#include <cstddef>
#include <cstdint>
#include <glm/ext/matrix_float4x4.hpp>
#include <glm/geometric.hpp>
#include <glm/vec3.hpp>
#include <glm/vec4.hpp>
#include <numbers>
#include <optional>
#include <panda/rendering/GraphicsProgram.hpp>
#include <panda/rendering/SampleCount.hpp>  // IWYU pragma: export
#include <panda/rendering/ShaderResources.hpp>
#include <panda/resources/Mesh.hpp>
#include <panda/resources/Texture.hpp>
#include <variant>
#include <vector>

namespace panda::rendering
{
/// @brief Shading model provided by Panda's built-in renderer.
enum class MaterialModel : std::uint8_t
{
    /// Metallic-roughness direct lighting; the mesh must provide normals.
    Lit,
    /// Base color without lighting; normals are not required.
    Unlit
};

/// @brief Mesh faces selected for rendering by a material.
enum class RenderFace : std::uint8_t
{
    /// Render front-facing triangles and cull back-facing triangles.
    Front,
    /// Render back-facing triangles and cull front-facing triangles.
    Back,
    /// Render both sides and orient back-facing shading normals inward.
    Both
};

/// @brief Alpha handling provided by Panda's built-in renderer.
enum class AlphaMode : std::uint8_t
{
    /// Render the entire surface as opaque, without using alpha for coverage.
    Opaque,
    /// Use alpha as a cutout: below alphaCutoff is invisible, otherwise fully opaque.
    Mask,
    /// Blend combined alpha over prior color draws; blended meshes do not cast shadows.
    Blend
};

/// @brief Program selection and material values shared by mesh draws.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
struct Material
{
    /// Direct GGX lighting or tone-mapped base color without lighting.
    MaterialModel model {MaterialModel::Lit};
    /// Linear RGBA material color multiplied by base-color texture, draw tint and vertex color.
    glm::vec4 baseColor {1.0F, 1.0F, 1.0F, 1.0F};
    /// Optional base-color map. If set, it must be uploaded RGBA8 sRGB, sampled, and from the rendered Engine;
    /// the mesh must declare TexCoord0. An empty handle contributes white.
    resources::Texture baseColorTexture {};
    /// Optional Lit-only linear metallic-roughness map. If set, it must be uploaded RGBA8 UNORM, sampled, and from
    /// the rendered Engine; the mesh must declare TexCoord0. Blue scales metallic and green scales roughness.
    /// An empty handle contributes white.
    resources::Texture metallicRoughnessTexture {};
    /// Optional emissive map. If set, it must be uploaded RGBA8 sRGB, sampled, and from the rendered Engine; the
    /// mesh must declare TexCoord0. Its RGB multiplies emissive; alpha is ignored. An empty handle contributes white.
    resources::Texture emissiveTexture {};
    /// Optional Lit-only tangent-space normal map. If set, it must be uploaded RGBA8 UNORM, sampled, and from the
    /// rendered Engine. Without TexCoord0 or Tangent, the map is ignored with a warning.
    resources::Texture normalTexture {};
    /// Finite multiplier for tangent-space normal-map X and Y components.
    float normalScale {1.0F};
    /// Linear RGB emissive multiplier, multiplied by emissiveTexture and added before tone mapping; defaults to black.
    glm::vec3 emissive {};
    /// Metallic response, clamped to [0,1] when uploaded.
    float metallic {0.0F};
    /// Perceptual roughness, clamped to [0,1] when uploaded.
    float roughness {1.0F};
    /// Mesh side(s) rendered by the built-in pipelines.
    RenderFace renderFace {RenderFace::Front};
    /// Whether to render opaque, cut out by alphaCutoff, or blend by alpha.
    AlphaMode alphaMode {AlphaMode::Opaque};
    /// Linear alpha threshold used by Mask materials; must be in [0,1].
    float alphaCutoff {0.5F};
    /// Optional Lit-only linear occlusion map. If set, it must be uploaded RGBA8 UNORM, sampled, and from the rendered
    /// Engine; the mesh must declare TexCoord0. Its red channel scales indirect lighting, not direct light or emission.
    /// An empty handle contributes white.
    resources::Texture occlusionTexture {};
    /// Finite multiplier for the occlusion map's effect, clamped to [0,1] when uploaded; defaults to full strength.
    float occlusionStrength {1.0F};
    /// Valid programs replace the camera stages for this mesh. Draws require a same-Engine standard-mesh program.
    /// This path supports renderer bindings. Choose StandardMesh when rendering opaque draws into a shadow map.
    GraphicsProgram shaderProgram {};
    /// Default named application bindings for the custom camera program.
    ShaderResources shaderResources {};
    /// @brief Compares the built-in material state used to group mesh instances.
    [[nodiscard]] auto isCompatibleForInstancing(const Material& other) const noexcept -> bool;
    /// @brief Hashes the built-in material state used to group mesh instances.
    [[nodiscard]] auto hashForInstancing() const noexcept -> std::size_t;
};

// NOLINTEND(misc-non-private-member-variables-in-classes)

/// @brief Creates the built-in material assigned to scene meshes by default.
[[nodiscard]] auto createStudioMaterial() -> Material;

/// @brief Camera data for one rendered view.
struct RenderCamera
{
    /// Combined projection and view transform; matrices multiply column vectors.
    glm::mat4 viewProjection {1.0F};
    /// World-space camera position in meters.
    glm::vec3 position {};
};

/// @brief One object-to-world transform and tint for a shared mesh draw.
struct DrawInstance
{
    /// Full transform from mesh-local to world space in column-major order.
    glm::mat4 modelMatrix {1.0F};
    /// Linear RGBA modulation multiplied by material and vertex color.
    glm::vec4 tint {1.0F, 1.0F, 1.0F, 1.0F};
};

/// @brief Shadow quality settings for one light.
struct ShadowSettings
{
    /// Optional shadow-map face width and height in texels (256, 512, 1024 or 2048).
    /// Empty selects 2048 for directional, 1024 for spot, or 512 per point-light face.
    std::optional<std::uint32_t> resolution {};
    /// Nonnegative bias subtracted from projected [0,1] shadow depth before comparison; default 0.0005.
    /// Larger values reduce self-shadowing but can detach shadows from their casters.
    float depthBias {0.0005F};
    /// Nonnegative offset of the receiver along its world-space normal before projection, in meters; default 0.02.
    /// Larger values reduce self-shadowing but can detach shadows from their casters.
    float normalOffset {0.02F};
};

/// @brief Shared color, intensity and shadow settings for a directional light.
struct DirectionalLightSettings
{
    /// Linear RGB light color.
    glm::vec3 color {1.0F, 1.0F, 1.0F};
    /// Nonnegative linear intensity multiplier.
    float intensity {3.0F};
    /// Optional dynamic shadow map; empty means this light has no shadow pass.
    std::optional<ShadowSettings> shadow {};
    /// Orthographic shadow width in meters; used only when `shadow` is set.
    float shadowCoverageMeters {30.0F};
};

/// @brief Shared color, intensity, range and shadow settings for a point light.
struct PointLightSettings
{
    /// Linear RGB light color.
    glm::vec3 color {1.0F};
    /// Nonnegative linear intensity multiplier.
    float intensity {1.0F};
    /// Positive finite distance in meters where the contribution reaches zero.
    float rangeMeters {10.0F};
    /// Optional dynamic shadow map; empty means this light has no shadow pass.
    std::optional<ShadowSettings> shadow {};
};

/// @brief Shared color, intensity, range, cone and shadow settings for a spot light.
struct SpotLightSettings
{
    /// Linear RGB light color.
    glm::vec3 color {1.0F};
    /// Nonnegative linear intensity multiplier.
    float intensity {1.0F};
    /// Positive finite distance in meters where the contribution reaches zero.
    float rangeMeters {10.0F};
    /// Radians from the light axis where angular falloff begins.
    float innerConeAngleRadians {};
    /// Radians from the light axis where angular falloff reaches zero.
    float outerConeAngleRadians {std::numbers::pi_v<float> / 4.0F};
    /// Optional dynamic shadow map; empty means this light has no shadow pass.
    std::optional<ShadowSettings> shadow {};
};

/// @brief One directional light; direction points from the light into the scene.
struct DirectionalLight
{
    /// World-space direction from the light into the scene; defaults along the negative unit diagonal.
    glm::vec3 direction {glm::normalize(glm::vec3 {-1.0F, -1.0F, -1.0F})};
    /// Color, intensity and shadow settings.
    DirectionalLightSettings settings {};
};

/// @brief Point light with finite range and inverse-square distance attenuation.
struct PointLight
{
    /// World-space position in meters.
    glm::vec3 position {};
    /// Color, intensity, range and shadow settings.
    PointLightSettings settings {};
};

/// @brief Spot light shining along its direction inside a smooth cone.
struct SpotLight
{
    /// World-space position in meters.
    glm::vec3 position {};
    /// World-space direction from the light into the scene; normalized by the renderer.
    glm::vec3 direction {0.0F, 0.0F, -1.0F};
    /// Color, intensity, range, cone and shadow settings.
    SpotLightSettings settings {};
};

/// @brief One built-in light type accepted by RenderView.
using Light = std::variant<DirectionalLight, PointLight, SpotLight>;

/// @brief Preprocessed image-based lighting supplied to one view.
/// Both textures must be uploaded linear RGBA16F cubemaps; diffuse irradiance has one mip and specular radiance has a
/// roughness-filtered mip chain. Render submission retains both handles through GPU completion.
struct EnvironmentLighting
{
    /// Diffuse irradiance sampled by the Lit shader for indirect diffuse response.
    resources::Texture diffuseIrradiance;
    /// Specular radiance prefiltered from sharp to rough across its mip levels.
    resources::Texture specularRadiance;
};

/// @brief Loaded environment with preprocessed IBL and a sharp background cubemap.
struct Environment
{
    /// Diffuse and roughness-filtered maps for lit materials.
    EnvironmentLighting lighting;
    /// Unfiltered environment used as the visible skybox.
    resources::Texture skybox;
};

/// @brief One uploaded mesh and material shared by its instances.
struct MeshDraw
{
    /// Retained GPU mesh with attributes compatible with its material.
    resources::Mesh mesh;
    /// Material values and program selection for this mesh.
    Material material {};
    /// Object transforms and tints sharing this mesh, material and bindings. Defaults to one identity instance; an
    /// empty list emits no draw.
    std::vector<DrawInstance> instances {DrawInstance {}};
    /// Optional replacement for the material's entire application binding snapshot for this draw.
    std::optional<ShaderResources> shaderResources {};
    /// Tests fragments against the scene depth buffer. Disabled draws do not write depth.
    bool depthTest {true};
};

/// @brief One custom draw generated from vertex and instance IDs.
struct ProceduralDraw
{
    /// Program created with `ShaderVertexInput::Procedural`; explicit shadow stages are required when it casts shadows.
    GraphicsProgram shaderProgram;
    /// Application resources used by its camera and shadow shaders and retained through submission.
    ShaderResources shaderResources {};
    /// Object-to-world transform supplied through Panda's standard draw constants.
    glm::mat4 modelMatrix {1.0F};
    /// Linear RGBA modulation supplied through Panda's standard draw constants.
    glm::vec4 tint {1.0F, 1.0F, 1.0F, 1.0F};
    /// Vertex count passed directly to `vkCmdDraw`; zero skips this draw.
    std::uint32_t vertexCount {};
    /// Instance count passed directly to `vkCmdDraw`; zero skips this draw.
    std::uint32_t instanceCount {};
};

/// @brief Transient application-owned inputs for one renderer frame.
/// The renderer copies draw values and retains mesh, texture, environment, skybox and shader resource handles through
/// GPU completion.
struct RenderView
{
    /// Camera used for mesh projection, view-dependent lighting and skybox orientation.
    RenderCamera camera {};
    /// Ordered lights used by Lit materials. Each light casts a shadow only when its `shadow` settings are present.
    std::vector<Light> lights {};
    /// Meshes to render; with no mesh, procedural or skybox draw the background is presented.
    std::vector<MeshDraw> meshes {};
    /// Requested MSAA for mesh draws. Panda uses the highest supported count at or below this request.
    /// Changing the effective configuration may allocate and wait for prior submissions of this renderer.
    SampleCount requestedSampleCount {SampleCount::Four};
    /// Optional preprocessed image-based lighting shared by Lit draws; absence keeps the simple ambient term.
    std::optional<EnvironmentLighting> environment {};
    /// Nonnegative multiplier for diffuse and specular environment lighting; it does not affect the skybox.
    float environmentIntensity {1.0F};
    /// Enables dynamic screen-space occlusion of environment lighting; material occlusion maps are independent.
    bool screenSpaceOcclusionEnabled {true};
    /// Optional uploaded linear HDR cubemap drawn as the background, independent of environment lighting.
    std::optional<resources::Texture> skybox {};
    /// Custom GPU-driven draws; their shaders read application buffers using vertex/instance IDs.
    std::vector<ProceduralDraw> proceduralDraws {};
    /// Linear RGB ambient term; intensity is stored separately.
    glm::vec3 ambientColor {1.0F};
    /// Nonnegative multiplier for ambientColor.
    float ambientIntensity {0.06F};
    /// Linear HDR solid background used when no skybox is set.
    glm::vec3 backgroundColor {0.025F, 0.035F, 0.05F};
};
}
