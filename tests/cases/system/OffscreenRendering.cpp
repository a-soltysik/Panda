#include <gtest/gtest.h>
#include <imgui.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <functional>
#include <glm/ext/matrix_transform.hpp>
#include <glm/ext/vector_float2.hpp>
#include <glm/ext/vector_float3.hpp>
#include <glm/ext/vector_float4.hpp>
#include <glm/ext/vector_uint2.hpp>
#include <glm/trigonometric.hpp>
#include <memory>
#include <optional>
#include <panda/Engine.hpp>
#include <panda/Error.hpp>
#include <panda/diagnostics/Assert.hpp>
#include <panda/geometry/Geometry.hpp>
#include <panda/geometry/Sphere.hpp>
#include <panda/geometry/VertexLayout.hpp>
#include <panda/image/Rgba8Image.hpp>
#include <panda/rendering/Camera.hpp>
#include <panda/rendering/FrameResult.hpp>
#include <panda/rendering/GraphicsProgram.hpp>
#include <panda/rendering/OffscreenTarget.hpp>
#include <panda/rendering/RenderView.hpp>
#include <panda/rendering/ShaderResources.hpp>
#include <panda/rendering/TextureFilteringPreset.hpp>
#include <panda/resources/Buffer.hpp>
#include <panda/resources/BufferRange.hpp>
#include <panda/resources/Mesh.hpp>
#include <panda/resources/PixelFormat.hpp>
#include <panda/resources/Texture.hpp>
#include <panda/submission/CompletionPoint.hpp>
#include <panda/submission/UploadBatch.hpp>
#include <ranges>
#include <span>
#include <string_view>
#include <test/application_shader/ShaderResources.hpp>
#include <tuple>
#include <utility>
#include <vector>

#include "EnvironmentLighting.hpp"
#include "LogCapture.hpp"
#include "RenderingTestSupport.hpp"
#include "resources/OffscreenTargetResource.hpp"
#include "resources/TextureResource.hpp"

namespace
{
auto createUploadedMesh(const panda::Engine& context, const panda::geometry::Geometry& geometry)
    -> panda::Result<panda::resources::Mesh>
{
    auto mesh = context.getResourceManager().createMeshForGeometry(geometry);
    if (!mesh)
    {
        return std::unexpected {mesh.error()};
    }
    auto batch = context.getSubmissionManager().createUploadBatch();
    if (const auto written = batch.write(*mesh, geometry); !written)
    {
        return std::unexpected {written.error()};
    }
    const auto completion = batch.submit();
    if (!completion)
    {
        return std::unexpected {completion.error()};
    }
    const auto waited = context.getSubmissionManager().waitCompletion(*completion, std::chrono::seconds {10});
    if (!waited)
    {
        return std::unexpected {waited.error()};
    }
    if (*waited != panda::submission::WaitStatus::Completed)
    {
        return std::unexpected {panda::makeError(panda::ErrorCode::Timeout, "Mesh upload timed out")};
    }
    return mesh;
}

auto createBlendQuad(const panda::Engine& context) -> panda::Result<panda::resources::Mesh>
{
    auto geometry = panda::geometry::Geometry {};
    geometry.vertices = {
        {.position = {-0.8F, -0.8F, 0.0F}, .normal = {}},
        {.position = {0.8F, -0.8F, 0.0F},  .normal = {}},
        {.position = {0.8F, 0.8F, 0.0F},   .normal = {}},
        {.position = {-0.8F, -0.8F, 0.0F}, .normal = {}},
        {.position = {0.8F, 0.8F, 0.0F},   .normal = {}},
        {.position = {-0.8F, 0.8F, 0.0F},  .normal = {}}
    };
    return createUploadedMesh(context, geometry);
}

auto makeBlendDraw(const panda::resources::Mesh& mesh, float z, glm::vec4 color) -> panda::rendering::MeshDraw
{
    auto transform = glm::mat4 {1.0F};
    transform[3].z = z;
    auto draw = panda::rendering::MeshDraw {.mesh = mesh,
                                            .instances = {panda::rendering::DrawInstance {.modelMatrix = transform}},
                                            .shaderResources = {}};
    draw.material.model = panda::rendering::MaterialModel::Unlit;
    draw.material.baseColor = color;
    draw.material.renderFace = panda::rendering::RenderFace::Both;
    draw.material.alphaMode = panda::rendering::AlphaMode::Blend;
    return draw;
}

auto makeBlendView(const panda::resources::Mesh& mesh, bool reverse) -> panda::Result<panda::rendering::RenderView>
{
    const auto camera = panda::rendering::createRenderCamera({
        .position = {0.0F, 0.0F, 3.0F},
        .target = {},
        .up = {0.0F, 1.0F, 0.0F},
        .aspectRatio = 1.0F,
        .lens = panda::rendering::PerspectiveLens {.verticalFieldOfViewRadians = 0.7853982F,
                     .nearPlane = 0.1F,
                     .farPlane = 20.0F}
    });
    if (!camera)
    {
        return std::unexpected {camera.error()};
    }
    auto view = panda::rendering::RenderView {.camera = *camera,
                                              .lights = {},
                                              .meshes = {},
                                              .environment = {},
                                              .skybox = {},
                                              .proceduralDraws = {}};
    const auto red = makeBlendDraw(mesh, 0.0F, {0.8F, 0.0F, 0.0F, 0.5F});
    const auto blue = makeBlendDraw(mesh, 0.25F, {0.0F, 0.0F, 0.7F, 0.5F});
    view.meshes = reverse ? std::vector {blue, red} : std::vector {red, blue};
    return view;
}

auto createTexturedQuad(const panda::Engine& context, glm::vec2 uvMin = {0.0F, 0.0F}, glm::vec2 uvMax = {64.0F, 64.0F})
    -> panda::Result<panda::resources::Mesh>
{
    auto geometry = panda::geometry::Geometry {
        .vertices = {{.position = {-0.8F, -0.8F, 0.0F}, .normal = {0.0F, 0.0F, 1.0F}, .uv = uvMin},
                     {.position = {0.8F, -0.8F, 0.0F}, .normal = {0.0F, 0.0F, 1.0F}, .uv = {uvMax.x, uvMin.y}},
                     {.position = {0.8F, 0.8F, 0.0F}, .normal = {0.0F, 0.0F, 1.0F}, .uv = uvMax},
                     {.position = {-0.8F, 0.8F, 0.0F}, .normal = {0.0F, 0.0F, 1.0F}, .uv = {uvMin.x, uvMax.y}}},
        .indices = std::vector<std::uint16_t> {0, 1, 2, 0, 2, 3}
    };
    auto mesh = context.getResourceManager().createMeshForGeometry(geometry);
    if (!mesh)
    {
        return std::unexpected {mesh.error()};
    }
    auto batch = context.getSubmissionManager().createUploadBatch();
    if (const auto written = batch.write(*mesh, geometry); !written)
    {
        return std::unexpected {written.error()};
    }
    const auto completion = batch.submit();
    if (!completion)
    {
        return std::unexpected {completion.error()};
    }
    const auto waited = context.getSubmissionManager().waitCompletion(*completion, std::chrono::seconds {10});
    if (!waited)
    {
        return std::unexpected {waited.error()};
    }
    if (*waited != panda::submission::WaitStatus::Completed)
    {
        return std::unexpected {panda::makeError(panda::ErrorCode::Timeout, "Textured quad upload timed out")};
    }
    return mesh;
}

auto makeTexturedView(const panda::resources::Mesh& mesh, const panda::resources::Texture& texture)
    -> panda::Result<panda::rendering::RenderView>
{
    const auto camera = panda::rendering::createRenderCamera({
        .position = {0.0F, 0.0F, 3.0F},
        .target = {},
        .up = {0.0F, 1.0F, 0.0F},
        .aspectRatio = 1.0F,
        .lens = panda::rendering::PerspectiveLens {.verticalFieldOfViewRadians = 0.7853982F,
                     .nearPlane = 0.1F,
                     .farPlane = 20.0F}
    });
    if (!camera)
    {
        return std::unexpected {camera.error()};
    }
    auto draw = panda::rendering::MeshDraw {.mesh = mesh, .shaderResources = {}};
    draw.material.model = panda::rendering::MaterialModel::Unlit;
    draw.material.renderFace = panda::rendering::RenderFace::Both;
    draw.material.baseColorTexture = texture;
    auto view = panda::rendering::RenderView {.camera = *camera,
                                              .lights = {},
                                              .meshes = {},
                                              .environment = {},
                                              .skybox = {},
                                              .proceduralDraws = {}};
    view.requestedSampleCount = panda::rendering::SampleCount::One;
    view.meshes.push_back(std::move(draw));
    return view;
}

auto solidTextureBytes(glm::uvec2 extent, std::array<std::uint8_t, 4> color) -> std::vector<std::byte>
{
    auto bytes = std::vector<std::byte>(static_cast<std::size_t>(extent.x) * extent.y * 4U);
    for (auto index = std::size_t {}; index < bytes.size(); index += 4U)
    {
        for (auto channel = std::size_t {}; channel < color.size(); ++channel)
        {
            bytes.at(index + channel) = static_cast<std::byte>(color.at(channel));
        }
    }
    return bytes;
}

auto toneMap(float value) -> float
{
    return std::clamp((value * ((2.51F * value) + 0.03F)) / ((value * ((2.43F * value) + 0.59F)) + 0.14F), 0.0F, 1.0F);
}

auto encodeSrgb(float value) -> float
{
    return value <= 0.0031308F ? value * 12.92F : (1.055F * std::pow(value, 1.0F / 2.4F)) - 0.055F;
}

auto toByte(float value) -> std::uint8_t
{
    return static_cast<std::uint8_t>(std::lround(std::clamp(value, 0.0F, 1.0F) * 255.0F));
}

auto expectedCenterPixel() -> std::array<std::uint8_t, 4>
{
    static constexpr auto composite = std::array {0.45F, 0.0F, 0.6F};
    return {toByte(encodeSrgb(toneMap(composite.at(0)))),
            toByte(encodeSrgb(toneMap(composite.at(1)))),
            toByte(encodeSrgb(toneMap(composite.at(2)))),
            255};
}

template <typename Value>
auto hasUnsupportedError(const std::expected<Value, panda::Error>& result) -> bool
{
    return !result && result.error().code == panda::ErrorCode::Unsupported;
}

auto pixelAt(const panda::image::Rgba8Image& image, std::uint32_t x, std::uint32_t y) -> std::array<std::uint8_t, 4>
{
    const auto offset = ((static_cast<std::size_t>(y) * image.extent.x) + x) * 4U;
    return {image.rgba.at(offset), image.rgba.at(offset + 1), image.rgba.at(offset + 2), image.rgba.at(offset + 3)};
}

auto renderEveryFilteringPreset(const panda::Engine& engine,
                                const panda::rendering::RenderView& view,
                                const panda::rendering::OffscreenTarget& target) -> panda::Result<void>
{
    for (const auto preset : std::array {panda::rendering::TextureFilteringPreset::Nearest,
                                         panda::rendering::TextureFilteringPreset::Bilinear,
                                         panda::rendering::TextureFilteringPreset::Trilinear,
                                         panda::rendering::TextureFilteringPreset::Anisotropic2x,
                                         panda::rendering::TextureFilteringPreset::Anisotropic4x,
                                         panda::rendering::TextureFilteringPreset::Anisotropic8x,
                                         panda::rendering::TextureFilteringPreset::Anisotropic16x})
    {
        if (const auto selected = engine.setTextureFilteringPreset(preset); !selected)
        {
            return std::unexpected {selected.error()};
        }
        const auto frame = engine.getOffscreenRenderer().beginFrame(target).and_then([&](auto&& frameScope) {
            return frameScope.render(view);
        });
        if (!frame)
        {
            return std::unexpected {frame.error()};
        }
        EXPECT_GE(frame->submission->effectiveAnisotropyLimit, 1.0F);
    }
    return {};
}

auto centerPixel(const panda::image::Rgba8Image& image) -> std::array<std::uint8_t, 4>
{
    return pixelAt(image, image.extent.x / 2, image.extent.y / 2);
}

auto makeSkyboxCamera(glm::vec3 position, glm::vec3 target, float farPlane = 20.0F)
    -> panda::Result<panda::rendering::RenderCamera>
{
    return panda::rendering::createRenderCamera({
        .position = position,
        .target = target,
        .up = {0.0F,                                              1.0F, 0.0F},
        .aspectRatio = 1.0F,
        .lens = panda::rendering::PerspectiveLens {.verticalFieldOfViewRadians = glm::radians(60.0F),
               .nearPlane = 0.1F,
               .farPlane = farPlane                                         }
    });
}

auto renderOffscreenPixels(const panda::submission::SubmissionManager& submissions,
                           const panda::rendering::OffscreenRenderer& renderer,
                           const panda::rendering::RenderView& view,
                           const panda::rendering::OffscreenTarget& target) -> panda::Result<panda::image::Rgba8Image>
{
    const auto frame = renderer.beginFrame(target).and_then([&](auto&& frameScope) {
        return frameScope.render(view);
    });
    if (!frame)
    {
        return std::unexpected {frame.error()};
    }
    return panda::test::rendering::readRenderedImage(submissions, renderer, target, frame->submission->completion);
}

auto makeSpecularEnvironmentView(const panda::rendering::RenderCamera& camera,
                                 const panda::resources::Texture& diffuse,
                                 const panda::resources::Texture& specular,
                                 const panda::resources::Mesh& sphere) -> panda::rendering::RenderView
{
    auto draw = panda::rendering::MeshDraw {.mesh = sphere, .shaderResources = {}};
    draw.material.model = panda::rendering::MaterialModel::Lit;
    draw.material.renderFace = panda::rendering::RenderFace::Both;
    draw.material.metallic = 1.0F;
    draw.material.roughness = 0.65F;
    auto view = panda::rendering::RenderView {.camera = camera,
                                              .lights = {},
                                              .meshes = {std::move(draw)},
                                              .environment = {},
                                              .skybox = {},
                                              .proceduralDraws = {}};
    view.environment =
        panda::rendering::EnvironmentLighting {.diffuseIrradiance = diffuse, .specularRadiance = specular};
    view.requestedSampleCount = panda::rendering::SampleCount::One;
    return view;
}

auto adjacentFacePixelsDiffer(const panda::image::Rgba8Image& first, const panda::image::Rgba8Image& second) -> bool
{
    constexpr auto positions = std::array {
        glm::uvec2 {106U, 26U},
        glm::uvec2 {116U, 26U},
        glm::uvec2 {126U, 26U},
        glm::uvec2 {106U, 32U},
        glm::uvec2 {116U, 32U},
        glm::uvec2 {126U, 32U},
        glm::uvec2 {106U, 38U},
        glm::uvec2 {116U, 38U},
        glm::uvec2 {126U, 38U}
    };
    return std::ranges::any_of(positions, [&first, &second](const auto& position) {
        return pixelAt(first, position.x, position.y) != pixelAt(second, position.x, position.y);
    });
}

auto generatedEnvironmentSampleCountsDifferOnAdjacentFace(const panda::Engine& engine,
                                                          const panda::rendering::OffscreenRenderer& renderer,
                                                          const panda::rendering::OffscreenTarget& target,
                                                          const panda::rendering::RenderCamera& camera,
                                                          const panda::resources::Texture& diffuse,
                                                          const panda::resources::Mesh& sphere) -> panda::Result<bool>
{
    auto singleSampleSpecular = panda::test::createGeneratedSpecularEnvironmentFixture(engine, 1);
    if (!singleSampleSpecular)
    {
        return std::unexpected {singleSampleSpecular.error()};
    }
    auto filteredSpecular = panda::test::createGeneratedSpecularEnvironmentFixture(engine, 128);
    if (!filteredSpecular)
    {
        return std::unexpected {filteredSpecular.error()};
    }
    const auto singleSampleView = makeSpecularEnvironmentView(camera, diffuse, *singleSampleSpecular, sphere);
    const auto singleSamplePixels =
        renderOffscreenPixels(engine.getSubmissionManager(), renderer, singleSampleView, target);
    if (!singleSamplePixels)
    {
        return std::unexpected {singleSamplePixels.error()};
    }
    const auto filteredView = makeSpecularEnvironmentView(camera, diffuse, *filteredSpecular, sphere);
    const auto filteredPixels = renderOffscreenPixels(engine.getSubmissionManager(), renderer, filteredView, target);
    if (!filteredPixels)
    {
        return std::unexpected {filteredPixels.error()};
    }
    return adjacentFacePixelsDiffer(*singleSamplePixels, *filteredPixels);
}

class OffscreenRenderBackendSystem : public testing::Test
{
protected:
    void SetUp() override
    {
        auto created = panda::Engine::create({.applicationName = "Panda offscreen rendering",
                                              .enableValidation = true,
                                              .enableFramePerformanceSampling = true});
        if (!created && created.error().code == panda::ErrorCode::Unsupported)
        {
            GTEST_SKIP() << created.error().message;
        }
        ASSERT_TRUE(created) << created.error().message;
        context.emplace(std::move(*created));
    }

    void TearDown() override
    {
        context.reset();
        panda::test::expectNoLogErrors(records);
    }

    auto activeEngine() -> panda::Engine&
    {
        return panda::expect(context, "Offscreen system test has no initialized Engine");
    }

    panda::test::LogRecords records;
    panda::test::ProcessSinkRegistration capture {records};
    std::optional<panda::Engine> context;
};
}

namespace
{
auto resourceProgram(const panda::Engine& engine) -> panda::Result<panda::rendering::GraphicsProgram>
{
    const auto vertex =
        panda::expect(test::application_shader::findShader("fixtures/shaders/application_resources.vert"),
                      "Find test vertex shader");
    const auto fragment =
        panda::expect(test::application_shader::findShader("fixtures/shaders/application_resources.frag"),
                      "Find test fragment shader");
    return engine.getResourceManager().createGraphicsProgram({
        .vertex = {.words = vertex.words,   .label = vertex.key  },
        .fragment = {.words = fragment.words, .label = fragment.key},
        .vertexInput = panda::rendering::ShaderVertexInput::StandardMesh,
        .shadow = panda::rendering::ShaderShadowMode::None
    });
}

auto applicationTextureDescription(std::string_view fragmentKey) -> panda::rendering::GraphicsProgramDesc
{
    const auto vertex = panda::expect(test::application_shader::findShader("fixtures/shaders/application_texture.vert"),
                                      "Find application texture vertex shader");
    const auto fragment =
        panda::expect(test::application_shader::findShader(fragmentKey), "Find application texture fragment shader");
    return {
        .vertex = {.words = vertex.words,   .label = vertex.key  },
        .fragment = {.words = fragment.words, .label = fragment.key},
        .vertexInput = panda::rendering::ShaderVertexInput::StandardMesh,
        .shadow = panda::rendering::ShaderShadowMode::None
    };
}

auto applicationTextureProgram(const panda::Engine& engine) -> panda::Result<panda::rendering::GraphicsProgram>
{
    return engine.getResourceManager().createGraphicsProgram(
        applicationTextureDescription("fixtures/shaders/application_texture.frag"));
}

auto createApplicationTexture(const panda::Engine& engine, std::array<std::uint8_t, 4> pixel)
    -> panda::Result<panda::resources::Texture>
{
    auto texture = engine.getResourceManager().createTexture({
        .extent = {1, 1},
        .format = panda::resources::PixelFormat::Rgba8Unorm,
        .usage = panda::resources::TextureUsage::Sampled | panda::resources::TextureUsage::TransferDestination
    });
    if (!texture)
    {
        return std::unexpected {texture.error()};
    }
    auto upload = engine.getSubmissionManager().createUploadBatch();
    if (const auto written = upload.write(*texture, std::as_bytes(std::span {pixel})); !written)
    {
        return std::unexpected {written.error()};
    }
    if (const auto submitted = upload.submit(); !submitted)
    {
        return std::unexpected {submitted.error()};
    }
    return std::move(*texture);
}

auto applicationTextureResources(const panda::resources::Texture& texture) -> panda::rendering::ShaderResources
{
    return panda::rendering::ShaderResources {
        std::vector {panda::rendering::ShaderResourceBinding {.name = "applicationImage", .resource = texture}}};
}

auto explicitShadowResourceProgram(const panda::Engine& engine) -> panda::Result<panda::rendering::GraphicsProgram>
{
    const auto vertex =
        panda::expect(test::application_shader::findShader("fixtures/shaders/application_resources.vert"),
                      "Find test vertex shader");
    const auto fragment =
        panda::expect(test::application_shader::findShader("fixtures/shaders/application_resources.frag"),
                      "Find test fragment shader");
    const auto shadow = panda::expect(test::application_shader::findShader("fixtures/shaders/application_shadow.vert"),
                                      "Find explicit shadow shader");
    return engine.getResourceManager().createGraphicsProgram({
        .vertex = {.words = vertex.words,                                  .label = vertex.key  },
        .fragment = {.words = fragment.words,                                .label = fragment.key},
        .vertexInput = panda::rendering::ShaderVertexInput::StandardMesh,
        .shadow = panda::rendering::ShaderShadowStages {.vertex = {.words = shadow.words, .label = shadow.key},
                   .fragment = std::nullopt                                                     }
    });
}

auto storageValue(const panda::Engine& engine, float value) -> panda::resources::Buffer
{
    const auto payload = std::array {value, 0.0F, 0.0F, 0.0F};
    const auto buffer = panda::expect(
        engine.getResourceManager().createBuffer(
            {.sizeBytes = sizeof(payload),
             .usage = panda::resources::BufferUsage::Storage | panda::resources::BufferUsage::TransferDestination}),
        "Create test storage buffer");
    auto upload = engine.getSubmissionManager().createUploadBatch();
    panda::expect(upload.write(buffer, 0, std::as_bytes(std::span {payload})), "Upload test storage value");
    std::ignore = panda::expect(upload.submit(), "Submit storage upload");
    return buffer;
}

auto resourceBindings(const panda::Engine& engine) -> panda::rendering::ShaderResources
{
    const auto values = std::array {0.9F, 0.0F, 0.0F, 0.0F};
    const auto bytes = std::as_bytes(std::span {values});
    return panda::rendering::ShaderResources {
        std::vector {panda::rendering::ShaderResourceBinding {
                         .name = "secondValues",
                         .resource = panda::resources::BufferRange {.buffer = storageValue(engine, 0.2F),
                                                                    .sizeBytes = sizeof(values)}},
                     panda::rendering::ShaderResourceBinding {
                         .name = "params",
                         .resource = panda::rendering::ShaderUniformBlock {.bytes = {bytes.begin(), bytes.end()}}},
                     panda::rendering::ShaderResourceBinding {
                         .name = "firstValues",
                         .resource = panda::resources::BufferRange {.buffer = storageValue(engine, 0.5F),
                                                                    .sizeBytes = sizeof(values)}}}
    };
}

auto proceduralProgram(const panda::Engine& engine) -> panda::Result<panda::rendering::GraphicsProgram>
{
    const auto vertex =
        panda::expect(test::application_shader::findShader("fixtures/shaders/procedural_resources.vert"),
                      "Find procedural vertex shader");
    const auto fragment =
        panda::expect(test::application_shader::findShader("fixtures/shaders/procedural_resources.frag"),
                      "Find procedural fragment shader");
    const auto shadow =
        panda::expect(test::application_shader::findShader("fixtures/shaders/procedural_resources_shadow.vert"),
                      "Find procedural shadow shader");
    return engine.getResourceManager().createGraphicsProgram({
        .vertex = {.words = vertex.words,                                  .label = vertex.key  },
        .fragment = {.words = fragment.words,                                .label = fragment.key},
        .vertexInput = panda::rendering::ShaderVertexInput::Procedural,
        .shadow = panda::rendering::ShaderShadowStages {.vertex = {.words = shadow.words, .label = shadow.key},
                   .fragment = std::nullopt                                                     }
    });
}

auto proceduralColorResources(const panda::Engine& engine) -> panda::Result<panda::rendering::ShaderResources>
{
    const auto colors = std::array {
        glm::vec4 {0.8F,  0.02F, 0.01F, 1.0F},
        glm::vec4 {0.01F, 0.02F, 0.8F,  1.0F}
    };
    auto buffer = engine.getResourceManager().createBuffer(
        {.sizeBytes = sizeof(colors),
         .usage = panda::resources::BufferUsage::Storage | panda::resources::BufferUsage::TransferDestination});
    if (!buffer)
    {
        return std::unexpected {buffer.error()};
    }
    auto upload = engine.getSubmissionManager().createUploadBatch();
    if (const auto written = upload.write(*buffer, 0, std::as_bytes(std::span {colors})); !written)
    {
        return std::unexpected {written.error()};
    }
    if (const auto submitted = upload.submit(); !submitted)
    {
        return std::unexpected {submitted.error()};
    }
    return panda::rendering::ShaderResources {std::vector {panda::rendering::ShaderResourceBinding {
        .name = "instanceColors",
        .resource = panda::resources::BufferRange {.buffer = std::move(*buffer), .sizeBytes = sizeof(colors)}}}};
}

auto renderApplicationTexture(const panda::Engine& engine,
                              const panda::rendering::OffscreenTarget& target,
                              panda::rendering::RenderView& view,
                              panda::resources::Texture& texture) -> panda::Result<std::array<std::uint8_t, 4>>
{
    view.meshes.front().material.shaderResources = applicationTextureResources(texture);
    const auto& renderer = engine.getOffscreenRenderer();
    auto frame = renderer.beginFrame(target).and_then([&](auto&& frameScope) {
        return frameScope.render(view);
    });
    if (!frame)
    {
        return std::unexpected {frame.error()};
    }
    view.meshes.front().material.shaderResources = {};
    texture = panda::resources::Texture {};
    return panda::test::rendering::readRenderedImage(engine.getSubmissionManager(),
                                                     renderer,
                                                     target,
                                                     frame->submission->completion)
        .transform([](const auto& pixels) {
            return centerPixel(pixels);
        });
}
}

TEST_F(OffscreenRenderBackendSystem, RendersImGuiWithoutAWindow)
{
    context.reset();
    auto created = panda::Engine::create(
        {.applicationName = "Panda headless ImGui", .enableValidation = true, .enableImGui = true});
    if (!created && created.error().code == panda::ErrorCode::Unsupported)
    {
        GTEST_SKIP() << created.error().message;
    }
    ASSERT_TRUE(created) << created.error().message;
    context.emplace(std::move(*created));
    auto& engine = activeEngine();
    ASSERT_TRUE(engine.getFeatures().imguiEnabled);
    auto target = engine.getResourceManager().createOffscreenTarget({
        .extent = {96, 64}
    });
    ASSERT_TRUE(target) << target.error().message;
    const auto& renderer = engine.getOffscreenRenderer();

    {
        auto abandoned = renderer.beginFrame(*target);
        ASSERT_TRUE(abandoned) << abandoned.error().message;
        const auto nested = renderer.beginFrame(*target);
        ASSERT_FALSE(nested);
        EXPECT_EQ(nested.error().code, panda::ErrorCode::ResourcesInUse);
        auto frame = std::move(*abandoned);
        ImGui::SetCurrentContext(&frame.getImGuiContext());
        ImGui::Begin("discarded headless UI");
        ImGui::End();
    }

    auto started = renderer.beginFrame(*target);
    ASSERT_TRUE(started) << started.error().message;
    ASSERT_TRUE(engine.getFeatures().imguiEnabled);
    auto frame = std::move(*started);
    EXPECT_DEATH(static_cast<void>(started->getImGuiContext()), "RenderFrame has no ImGui context");
    ImGui::SetCurrentContext(&frame.getImGuiContext());
    ImGui::Begin("headless UI");
    ImGui::TextUnformatted("Rendered without platform input");
    ImGui::End();
    ImGui::GetForegroundDrawList()->AddLine({2.0F, 2.0F}, {48.0F, 32.0F}, IM_COL32(255, 64, 32, 255), 2.0F);

    const auto rendered = frame.render(panda::rendering::RenderView {});
    ASSERT_TRUE(rendered) << rendered.error().message;
    ASSERT_TRUE(rendered->presentation);
    EXPECT_EQ(*rendered->presentation, panda::rendering::PresentationStatus::NotApplicable);
    ASSERT_NE(ImGui::GetDrawData(), nullptr);
    EXPECT_GT(ImGui::GetDrawData()->CmdListsCount, 0);
    const auto repeated = frame.render(panda::rendering::RenderView {});
    ASSERT_FALSE(repeated);
    EXPECT_EQ(repeated.error().code, panda::ErrorCode::InvalidArgument);

    auto emptyUi = renderer.beginFrame(*target);
    ASSERT_TRUE(emptyUi) << emptyUi.error().message;
    const auto emptyRendered = emptyUi->render(panda::rendering::RenderView {});
    ASSERT_TRUE(emptyRendered) << emptyRendered.error().message;
}

TEST_F(OffscreenRenderBackendSystem, RequiresTheImGuiFeatureBeforeAccessingAFrameContext)
{
    auto& engine = activeEngine();
    EXPECT_FALSE(engine.getFeatures().imguiEnabled);
    const auto target = engine.getResourceManager().createOffscreenTarget({
        .extent = {16, 16}
    });
    ASSERT_TRUE(target) << target.error().message;
    const auto frame = engine.getOffscreenRenderer().beginFrame(*target);
    ASSERT_TRUE(frame) << frame.error().message;

    EXPECT_DEATH(static_cast<void>(frame->getImGuiContext()), "RenderFrame has no ImGui context");
}

TEST_F(OffscreenRenderBackendSystem, BindsNamedUniformAndStorageBuffersAcrossSets)
{
    auto& engine = activeEngine();
    const auto program = resourceProgram(engine);
    ASSERT_TRUE(program) << program.error().message;
    const auto mesh = createBlendQuad(engine);
    ASSERT_TRUE(mesh) << mesh.error().message;
    auto target = engine.getResourceManager().createOffscreenTarget({
        .extent = {24, 24}
    });
    ASSERT_TRUE(target) << target.error().message;
    auto draw = panda::rendering::MeshDraw {.mesh = *mesh, .shaderResources = {}};
    draw.material.shaderProgram = *program;
    draw.material.renderFace = panda::rendering::RenderFace::Both;
    draw.material.shaderResources = resourceBindings(engine);
    auto view = panda::rendering::RenderView {.camera = {},
                                              .lights = {},
                                              .meshes = {std::move(draw)},
                                              .environment = {},
                                              .skybox = {},
                                              .proceduralDraws = {}};
    const auto& renderer = engine.getOffscreenRenderer();
    view.meshes.front().shaderResources = panda::rendering::ShaderResources {};
    const auto missing = renderer.beginFrame(*target).and_then([&](auto&& frameScope) {
        return frameScope.render(view);
    });
    ASSERT_FALSE(missing);
    EXPECT_EQ(missing.error().code, panda::ErrorCode::InvalidArgument);
    view.meshes.front().shaderResources.reset();
    const auto frame = renderer.beginFrame(*target).and_then([&](auto&& frameScope) {
        return frameScope.render(view);
    });
    ASSERT_TRUE(frame) << frame.error().message;
    view.meshes.clear();
    const auto readback = panda::test::rendering::readRenderedImage(activeEngine().getSubmissionManager(),
                                                                    renderer,
                                                                    *target,
                                                                    frame->submission->completion);
    ASSERT_TRUE(readback) << readback.error().message;
    const auto pixel = centerPixel(*readback);
    EXPECT_GT(pixel.at(0), pixel.at(1));
    EXPECT_GT(pixel.at(1), pixel.at(2));
    EXPECT_GT(pixel.at(2), 50U);
}

TEST_F(OffscreenRenderBackendSystem, BindsAndRetainsNamedSampledTextures)
{
    auto& engine = activeEngine();
    const auto program = applicationTextureProgram(engine);
    ASSERT_TRUE(program) << program.error().message;
    const auto mesh = createBlendQuad(engine);
    ASSERT_TRUE(mesh) << mesh.error().message;
    const auto target = engine.getResourceManager().createOffscreenTarget({
        .extent = {24, 24}
    });
    ASSERT_TRUE(target) << target.error().message;
    auto draw = panda::rendering::MeshDraw {.mesh = *mesh, .shaderResources = {}};
    draw.material.shaderProgram = *program;
    draw.material.renderFace = panda::rendering::RenderFace::Both;
    auto view = panda::rendering::RenderView {.camera = {},
                                              .lights = {},
                                              .meshes = {std::move(draw)},
                                              .environment = {},
                                              .skybox = {},
                                              .proceduralDraws = {}};
    auto missingUpload = engine.getResourceManager().createTexture({
        .extent = {1, 1},
        .format = panda::resources::PixelFormat::Rgba8Unorm,
        .usage = panda::resources::TextureUsage::Sampled | panda::resources::TextureUsage::TransferDestination
    });
    ASSERT_TRUE(missingUpload) << missingUpload.error().message;
    view.meshes.front().material.shaderResources = applicationTextureResources(*missingUpload);
    const auto rejected = engine.getOffscreenRenderer().beginFrame(*target).and_then([&](auto&& frameScope) {
        return frameScope.render(view);
    });
    ASSERT_FALSE(rejected);
    EXPECT_EQ(rejected.error().code, panda::ErrorCode::InvalidArgument);

    auto redTexture = createApplicationTexture(engine, {255, 8, 4, 255});
    ASSERT_TRUE(redTexture) << redTexture.error().message;
    const auto red = renderApplicationTexture(engine, *target, view, *redTexture);
    ASSERT_TRUE(red) << red.error().message;
    auto blueTexture = createApplicationTexture(engine, {4, 8, 255, 255});
    ASSERT_TRUE(blueTexture) << blueTexture.error().message;
    const auto blue = renderApplicationTexture(engine, *target, view, *blueTexture);
    ASSERT_TRUE(blue) << blue.error().message;
    EXPECT_GT(red->at(0), red->at(2));
    EXPECT_GT(blue->at(2), blue->at(0));
}

TEST_F(OffscreenRenderBackendSystem, ReloadsGraphicsProgramCopiesAndKeepsLastRevisionOnAbiMismatch)
{
    auto& engine = activeEngine();
    auto program = applicationTextureProgram(engine);
    ASSERT_TRUE(program) << program.error().message;
    auto programCopy = *program;
    EXPECT_EQ(programCopy, *program);
    const auto programHash = std::hash<panda::rendering::GraphicsProgram> {}(programCopy);
    EXPECT_EQ(programHash, std::hash<panda::rendering::GraphicsProgram> {}(*program));
    const auto mesh = createBlendQuad(engine);
    ASSERT_TRUE(mesh) << mesh.error().message;
    const auto target = engine.getResourceManager().createOffscreenTarget({
        .extent = {24, 24}
    });
    ASSERT_TRUE(target) << target.error().message;
    auto draw = panda::rendering::MeshDraw {.mesh = *mesh, .shaderResources = {}};
    draw.material.shaderProgram = programCopy;
    draw.material.renderFace = panda::rendering::RenderFace::Both;
    auto view = panda::rendering::RenderView {.camera = {},
                                              .lights = {},
                                              .meshes = {std::move(draw)},
                                              .environment = {},
                                              .skybox = {},
                                              .proceduralDraws = {}};
    auto movedProgram = std::move(programCopy);
    EXPECT_EQ(movedProgram, *program);
    EXPECT_EQ(std::hash<panda::rendering::GraphicsProgram> {}(movedProgram), programHash);
    // The public owner deliberately supports querying its moved-from state.
    // NOLINTNEXTLINE(bugprone-use-after-move,clang-analyzer-cplusplus.Move,hicpp-invalid-access-moved)
    EXPECT_FALSE(programCopy.isValid());

    const auto reload = engine.getResourceManager().reloadGraphicsProgram(
        *program,
        applicationTextureDescription("fixtures/shaders/application_texture_reloaded.frag"));
    ASSERT_TRUE(reload) << reload.error().message;
    EXPECT_EQ(movedProgram, *program);
    EXPECT_EQ(std::hash<panda::rendering::GraphicsProgram> {}(movedProgram), programHash);

    auto redTexture = createApplicationTexture(engine, {255, 8, 4, 255});
    ASSERT_TRUE(redTexture) << redTexture.error().message;
    const auto reloaded = renderApplicationTexture(engine, *target, view, *redTexture);
    ASSERT_TRUE(reloaded) << reloaded.error().message;
    EXPECT_GT(reloaded->at(2), reloaded->at(0));

    const auto incompatible = engine.getResourceManager().reloadGraphicsProgram(
        *program,
        applicationTextureDescription("fixtures/shaders/application_texture_incompatible.frag"));
    ASSERT_FALSE(incompatible);
    EXPECT_EQ(incompatible.error().code, panda::ErrorCode::InvalidArgument);

    auto retainedTexture = createApplicationTexture(engine, {255, 8, 4, 255});
    ASSERT_TRUE(retainedTexture) << retainedTexture.error().message;
    const auto retained = renderApplicationTexture(engine, *target, view, *retainedTexture);
    ASSERT_TRUE(retained) << retained.error().message;
    EXPECT_GT(retained->at(2), retained->at(0));
    movedProgram = panda::rendering::GraphicsProgram {};
    EXPECT_FALSE(movedProgram.isValid());
    EXPECT_EQ(movedProgram, panda::rendering::GraphicsProgram {});
    EXPECT_EQ(std::hash<panda::rendering::GraphicsProgram> {}(movedProgram),
              std::hash<panda::rendering::GraphicsProgram> {}(panda::rendering::GraphicsProgram {}));
}

TEST_F(OffscreenRenderBackendSystem, RejectsForeignProgramAndMissingShadowVariant)
{
    auto& engine = activeEngine();
    auto otherEngine = panda::Engine::create();
    ASSERT_TRUE(otherEngine) << otherEngine.error().message;
    const auto foreignProgram = applicationTextureProgram(*otherEngine);
    ASSERT_TRUE(foreignProgram) << foreignProgram.error().message;
    const auto mesh = createBlendQuad(engine);
    ASSERT_TRUE(mesh) << mesh.error().message;
    const auto target = engine.getResourceManager().createOffscreenTarget({
        .extent = {24, 24}
    });
    ASSERT_TRUE(target) << target.error().message;

    auto view =
        panda::rendering::RenderView {.camera = {},
                                      .lights = {},
                                      .meshes = {panda::rendering::MeshDraw {.mesh = *mesh, .shaderResources = {}}},
                                      .environment = {},
                                      .skybox = {},
                                      .proceduralDraws = {}};
    view.meshes.front().material.shaderProgram = *foreignProgram;
    const auto foreignResult = engine.getOffscreenRenderer().beginFrame(*target).and_then([&](auto&& frameScope) {
        return frameScope.render(view);
    });
    ASSERT_FALSE(foreignResult);
    EXPECT_EQ(foreignResult.error().code, panda::ErrorCode::InvalidArgument);

    const auto localProgram = applicationTextureProgram(engine);
    ASSERT_TRUE(localProgram) << localProgram.error().message;
    view.meshes.front().material.shaderProgram = *localProgram;
    view.lights.emplace_back(
        panda::rendering::DirectionalLight {.settings = {.shadow = panda::rendering::ShadowSettings {}}});
    const auto missingShadow = engine.getOffscreenRenderer().beginFrame(*target).and_then([&](auto&& frameScope) {
        return frameScope.render(view);
    });
    ASSERT_FALSE(missingShadow);
    EXPECT_EQ(missingShadow.error().code, panda::ErrorCode::InvalidArgument);
}

TEST_F(OffscreenRenderBackendSystem, UsesExplicitShadowVariantWithCameraApplicationResources)
{
    auto& engine = activeEngine();
    const auto program = explicitShadowResourceProgram(engine);
    ASSERT_TRUE(program) << program.error().message;
    const auto mesh = createBlendQuad(engine);
    ASSERT_TRUE(mesh) << mesh.error().message;
    const auto target = engine.getResourceManager().createOffscreenTarget({
        .extent = {24, 24}
    });
    ASSERT_TRUE(target) << target.error().message;
    const auto camera = makeSkyboxCamera({0.0F, 0.0F, 3.0F}, {});
    ASSERT_TRUE(camera) << camera.error().message;

    auto draw = panda::rendering::MeshDraw {.mesh = *mesh, .shaderResources = {}};
    draw.material.shaderProgram = *program;
    draw.material.renderFace = panda::rendering::RenderFace::Both;
    draw.material.shaderResources = resourceBindings(engine);
    auto view = panda::rendering::RenderView {
        .camera = *camera,
        .lights = {panda::rendering::DirectionalLight {.settings = {.shadow = panda::rendering::ShadowSettings {}}}},
        .meshes = {std::move(draw)},
        .environment = {},
        .skybox = {},
        .proceduralDraws = {}};
    view.requestedSampleCount = panda::rendering::SampleCount::One;

    const auto frame = engine.getOffscreenRenderer().beginFrame(*target).and_then([&](auto&& frameScope) {
        return frameScope.render(view);
    });
    ASSERT_TRUE(frame) << frame.error().message;
    view.meshes.clear();
    const auto readback = panda::test::rendering::readRenderedImage(engine.getSubmissionManager(),
                                                                    engine.getOffscreenRenderer(),
                                                                    *target,
                                                                    frame->submission->completion);
    ASSERT_TRUE(readback) << readback.error().message;
    const auto pixel = centerPixel(*readback);
    EXPECT_GT(pixel.at(0), pixel.at(1));
    EXPECT_GT(pixel.at(1), pixel.at(2));
}

TEST_F(OffscreenRenderBackendSystem, DrawsProceduralInstancesFromNamedStorageBuffer)
{
    auto& engine = activeEngine();
    const auto program = proceduralProgram(engine);
    ASSERT_TRUE(program) << program.error().message;
    const auto resources = proceduralColorResources(engine);
    ASSERT_TRUE(resources) << resources.error().message;
    const auto target = engine.getResourceManager().createOffscreenTarget({
        .extent = {24, 24}
    });
    ASSERT_TRUE(target) << target.error().message;
    const auto camera = makeSkyboxCamera({0.0F, 0.0F, 3.0F}, {});
    ASSERT_TRUE(camera) << camera.error().message;

    auto view = panda::rendering::RenderView {
        .camera = *camera,
        .lights = {panda::rendering::DirectionalLight {.settings = {.shadow = panda::rendering::ShadowSettings {}}}},
        .meshes = {},
        .environment = {},
        .skybox = {},
        .proceduralDraws = {
            {.shaderProgram = *program, .shaderResources = *resources, .vertexCount = 3, .instanceCount = 2}}};
    const auto& renderer = engine.getOffscreenRenderer();
    const auto frame = renderer.beginFrame(*target).and_then([&](auto&& frameScope) {
        return frameScope.render(view);
    });
    ASSERT_TRUE(frame) << frame.error().message;
    view.proceduralDraws.clear();
    const auto readback = panda::test::rendering::readRenderedImage(activeEngine().getSubmissionManager(),
                                                                    renderer,
                                                                    *target,
                                                                    frame->submission->completion);
    ASSERT_TRUE(readback) << readback.error().message;
    const auto pixelAt = [&readback](std::uint32_t x, std::uint32_t y) {
        const auto offset = ((static_cast<std::size_t>(y) * readback->extent.x) + x) * 4;
        return std::span<const std::uint8_t> {readback->rgba}.subspan(offset, 4);
    };
    const auto left = pixelAt(6, 12);
    const auto right = pixelAt(18, 12);
    EXPECT_GT(left[0], 100U);
    EXPECT_LT(left[2], 50U);
    EXPECT_GT(right[2], 100U);
    EXPECT_LT(right[0], 50U);

    view.proceduralDraws.push_back(
        {.shaderProgram = *program, .shaderResources = {}, .vertexCount = 3, .instanceCount = 0});
    const auto emptyFrame = renderer.beginFrame(*target).and_then([&](auto&& frameScope) {
        return frameScope.render(view);
    });
    ASSERT_TRUE(emptyFrame) << emptyFrame.error().message;
}

TEST_F(OffscreenRenderBackendSystem, RejectsInvalidSampleCountsAndMeshVertexLayouts)
{
    auto& engine = activeEngine();
    const auto target = engine.getResourceManager().createOffscreenTarget({
        .extent = {24, 24}
    });
    ASSERT_TRUE(target) << target.error().message;

    auto view = panda::rendering::RenderView {};
    // NOLINTNEXTLINE(clang-analyzer-optin.core.EnumCastOutOfRange) -- Test invalid render input.
    view.requestedSampleCount = static_cast<panda::rendering::SampleCount>(3);
    const auto invalidSampleCount = engine.getOffscreenRenderer().beginFrame(*target).and_then([&](auto&& frameScope) {
        return frameScope.render(view);
    });
    ASSERT_FALSE(invalidSampleCount);
    EXPECT_EQ(invalidSampleCount.error().code, panda::ErrorCode::InvalidArgument);

    view.requestedSampleCount = panda::rendering::SampleCount::One;
    const auto uploadOnlyMesh = engine.getResourceManager().createMesh(
        {.vertexCount = 3, .vertexStrideBytes = 12, .indices = std::nullopt, .attributes = {}});
    ASSERT_TRUE(uploadOnlyMesh) << uploadOnlyMesh.error().message;
    view.meshes.push_back(panda::rendering::MeshDraw {.mesh = *uploadOnlyMesh,
                                                      .material = panda::rendering::Material {},
                                                      .instances = {panda::rendering::DrawInstance {}},
                                                      .shaderResources = std::nullopt});
    const auto missingPosition = engine.getOffscreenRenderer().beginFrame(*target).and_then([&](auto&& frameScope) {
        return frameScope.render(view);
    });
    ASSERT_FALSE(missingPosition);
    EXPECT_EQ(missingPosition.error().code, panda::ErrorCode::InvalidArgument);

    const auto positionOnlyMesh = engine.getResourceManager().createMesh(
        {.vertexCount = 3,
         .vertexStrideBytes = 12,
         .indices = std::nullopt,
         .attributes = {{.semantic = panda::geometry::VertexAttributeSemantic::Position,
                         .format = panda::geometry::VertexAttributeFormat::Float3,
                         .offsetBytes = 0}}});
    ASSERT_TRUE(positionOnlyMesh) << positionOnlyMesh.error().message;
    view.meshes.front().mesh = *positionOnlyMesh;
    const auto missingNormal = engine.getOffscreenRenderer().beginFrame(*target).and_then([&](auto&& frameScope) {
        return frameScope.render(view);
    });
    ASSERT_FALSE(missingNormal);
    EXPECT_EQ(missingNormal.error().code, panda::ErrorCode::InvalidArgument);
}

TEST_F(OffscreenRenderBackendSystem, BatchedMeshInstancesMatchSeparateDrawsAndShadows)
{
    auto& engine = activeEngine();
    auto geometry = panda::geometry::Geometry {
        .vertices = {{.position = {-0.8F, -0.8F, 0.0F}, .normal = {0.0F, 0.0F, 1.0F}},
                     {.position = {0.8F, -0.8F, 0.0F}, .normal = {0.0F, 0.0F, 1.0F}},
                     {.position = {0.8F, 0.8F, 0.0F}, .normal = {0.0F, 0.0F, 1.0F}},
                     {.position = {-0.8F, 0.8F, 0.0F}, .normal = {0.0F, 0.0F, 1.0F}}},
        .indices = std::vector<std::uint16_t> {0, 1, 2, 0, 2, 3}
    };
    const auto mesh = createUploadedMesh(engine, geometry);
    if (hasUnsupportedError(mesh))
    {
        GTEST_SKIP() << mesh.error().message;
    }
    ASSERT_TRUE(mesh) << mesh.error().message;
    auto target = engine.getResourceManager().createOffscreenTarget({
        .extent = {48, 48}
    });
    if (hasUnsupportedError(target))
    {
        GTEST_SKIP() << target.error().message;
    }
    ASSERT_TRUE(target) << target.error().message;
    const auto camera = makeSkyboxCamera({0.0F, 0.0F, 3.0F}, {0.0F, 0.0F, -0.2F});
    ASSERT_TRUE(camera) << camera.error().message;

    auto receiver = panda::rendering::MeshDraw {.mesh = *mesh, .shaderResources = {}};
    receiver.instances.front().modelMatrix = glm::translate(glm::mat4 {1.0F}, glm::vec3 {0.0F, 0.0F, -0.45F}) *
                                             glm::scale(glm::mat4 {1.0F}, glm::vec3 {1.8F, 1.8F, 1.0F});
    receiver.material.baseColor = {0.75F, 0.75F, 0.75F, 1.0F};

    auto batch = panda::rendering::MeshDraw {.mesh = *mesh, .shaderResources = {}};
    batch.material.model = panda::rendering::MaterialModel::Unlit;
    batch.material.renderFace = panda::rendering::RenderFace::Both;
    batch.instances = {
        panda::rendering::DrawInstance {
                                        .modelMatrix = glm::translate(glm::mat4 {1.0F}, glm::vec3 {-0.42F, 0.0F, 0.0F}) *
                           glm::scale(glm::mat4 {1.0F},                             glm::vec3 {0.28F, 0.28F, 1.0F}),
                                        .tint = {1.0F, 0.0F, 0.0F, 1.0F}},
        panda::rendering::DrawInstance {.modelMatrix = glm::translate(glm::mat4 {1.0F}, glm::vec3 {0.42F, 0.0F, 0.0F}) *
                                                       glm::scale(glm::mat4 {1.0F}, glm::vec3 {0.28F, 0.28F, 1.0F}),
                                        .tint = {0.0F, 1.0F, 0.0F, 1.0F}}
    };
    const auto light = panda::rendering::DirectionalLight {
        .direction = {0.45F, 0.0F, -0.89F},
        .settings = {.shadow = panda::rendering::ShadowSettings {.resolution = 256U}}
    };
    auto batchView = panda::rendering::RenderView {
        .camera = *camera,
        .lights = {light},
        .meshes = {receiver, batch},
        .environment = {},
        .skybox = {},
        .proceduralDraws = {}
    };
    const auto& renderer = engine.getOffscreenRenderer();
    const auto batchedPixels =
        renderOffscreenPixels(activeEngine().getSubmissionManager(), renderer, batchView, *target);
    ASSERT_TRUE(batchedPixels) << batchedPixels.error().message;

    auto separateView = batchView;
    separateView.meshes = {receiver};
    for (const auto& instance : batch.instances)
    {
        auto draw = batch;
        draw.instances = {instance};
        separateView.meshes.push_back(std::move(draw));
    }
    const auto separatePixels =
        renderOffscreenPixels(activeEngine().getSubmissionManager(), renderer, separateView, *target);
    ASSERT_TRUE(separatePixels) << separatePixels.error().message;
    EXPECT_EQ(batchedPixels->rgba, separatePixels->rgba);

    const auto redPixels = std::ranges::count_if(std::views::iota(std::size_t {}, batchedPixels->rgba.size() / 4U),
                                                 [&](const auto pixelIndex) {
                                                     const auto offset = pixelIndex * 4U;
                                                     return batchedPixels->rgba.at(offset) > 80U &&
                                                            batchedPixels->rgba.at(offset + 1U) < 60U;
                                                 });
    const auto greenPixels = std::ranges::count_if(std::views::iota(std::size_t {}, batchedPixels->rgba.size() / 4U),
                                                   [&](const auto pixelIndex) {
                                                       const auto offset = pixelIndex * 4U;
                                                       return batchedPixels->rgba.at(offset + 1U) > 80U &&
                                                              batchedPixels->rgba.at(offset) < 60U;
                                                   });
    EXPECT_GT(redPixels, 0U);
    EXPECT_GT(greenPixels, 0U);

    std::get<panda::rendering::DirectionalLight>(batchView.lights.front()).settings.shadow.reset();
    const auto unshadowedPixels =
        renderOffscreenPixels(activeEngine().getSubmissionManager(), renderer, batchView, *target);
    ASSERT_TRUE(unshadowedPixels) << unshadowedPixels.error().message;
    EXPECT_NE(batchedPixels->rgba, unshadowedPixels->rgba);
}

TEST_F(OffscreenRenderBackendSystem, ReadsBlendedPixelsIndependentOfInputDrawOrder)
{
    auto createdTarget = activeEngine().getResourceManager().createOffscreenTarget({
        .extent = {32, 32}
    });
    if (hasUnsupportedError(createdTarget))
    {
        GTEST_SKIP() << createdTarget.error().message;
    }
    ASSERT_TRUE(createdTarget) << createdTarget.error().message;
    auto target = std::move(*createdTarget);
    auto mesh = createBlendQuad(activeEngine());
    if (hasUnsupportedError(mesh))
    {
        GTEST_SKIP() << mesh.error().message;
    }
    ASSERT_TRUE(mesh) << mesh.error().message;
    auto firstView = makeBlendView(*mesh, true);
    ASSERT_TRUE(firstView) << firstView.error().message;
    const auto skybox = panda::test::createSkyboxFixture(activeEngine());
    if (hasUnsupportedError(skybox))
    {
        GTEST_SKIP() << skybox.error().message;
    }
    ASSERT_TRUE(skybox) << skybox.error().message;
    firstView->skybox = *skybox;
    const auto firstFrame = activeEngine().getOffscreenRenderer().beginFrame(target).and_then([&](auto&& frameScope) {
        return frameScope.render(*firstView);
    });
    ASSERT_TRUE(firstFrame) << firstFrame.error().message;
    ASSERT_TRUE(firstFrame->presentation);
    EXPECT_EQ(*firstFrame->presentation, panda::rendering::PresentationStatus::NotApplicable);
    EXPECT_TRUE(firstFrame->submission->completion.isValid());
    const auto firstReadback = panda::test::rendering::readRenderedImage(activeEngine().getSubmissionManager(),
                                                                         activeEngine().getOffscreenRenderer(),
                                                                         target,
                                                                         firstFrame->submission->completion);
    ASSERT_TRUE(firstReadback) << firstReadback.error().message;
    if (activeEngine().getFeatures().performance.isGpuTimestampSamplingEnabled)
    {
        const auto sample = activeEngine().getPerformanceManager().getLatestSample();
        ASSERT_TRUE(sample) << sample.error().message;
        const auto& latest = *sample;
        ASSERT_TRUE(latest);
        EXPECT_EQ(latest.value().frameIndex, 0U);
    }

    auto secondView = makeBlendView(*mesh, false);
    ASSERT_TRUE(secondView) << secondView.error().message;
    secondView->skybox = *skybox;
    const auto secondFrame = activeEngine().getOffscreenRenderer().beginFrame(target).and_then([&](auto&& frameScope) {
        return frameScope.render(*secondView);
    });
    ASSERT_TRUE(secondFrame) << secondFrame.error().message;
    const auto staleReadback = panda::test::rendering::readRenderedImage(activeEngine().getSubmissionManager(),
                                                                         activeEngine().getOffscreenRenderer(),
                                                                         target,
                                                                         firstFrame->submission->completion);
    ASSERT_FALSE(staleReadback);
    EXPECT_EQ(staleReadback.error().code, panda::ErrorCode::InvalidArgument);
    const auto secondReadback = panda::test::rendering::readRenderedImage(activeEngine().getSubmissionManager(),
                                                                          activeEngine().getOffscreenRenderer(),
                                                                          target,
                                                                          secondFrame->submission->completion);
    ASSERT_TRUE(secondReadback) << secondReadback.error().message;
    ASSERT_EQ(firstReadback->rgba.size(), 32U * 32U * 4U);
    ASSERT_EQ(secondReadback->rgba.size(), firstReadback->rgba.size());

    auto smallerTarget = activeEngine().getResourceManager().createOffscreenTarget({
        .extent = {16, 24}
    });
    ASSERT_TRUE(smallerTarget) << smallerTarget.error().message;
    const auto resizedFrame =
        activeEngine().getOffscreenRenderer().beginFrame(*smallerTarget).and_then([&](auto&& frameScope) {
            return frameScope.render(*secondView);
        });
    ASSERT_TRUE(resizedFrame) << resizedFrame.error().message;
    const auto resizedReadback = panda::test::rendering::readRenderedImage(activeEngine().getSubmissionManager(),
                                                                           activeEngine().getOffscreenRenderer(),
                                                                           *smallerTarget,
                                                                           resizedFrame->submission->completion);
    ASSERT_TRUE(resizedReadback) << resizedReadback.error().message;
    const auto smallerExtent = glm::uvec2 {16, 24};
    EXPECT_EQ(resizedReadback->extent, smallerExtent);
    EXPECT_EQ(resizedReadback->rgba.size(), 16U * 24U * 4U);
    if (activeEngine().getFeatures().performance.isGpuTimestampSamplingEnabled)
    {
        auto& performance = activeEngine().getPerformanceManager();
        const auto samples = performance.takeAvailableSamples();
        ASSERT_TRUE(samples) << samples.error().message;
        EXPECT_EQ(samples->size(), 3U);
    }

    const auto expected = expectedCenterPixel();
    const auto first = centerPixel(*firstReadback);
    const auto second = centerPixel(*secondReadback);
    for (auto channel = std::size_t {}; channel < expected.size(); ++channel)
    {
        EXPECT_NEAR(first.at(channel), expected.at(channel), 8);
        EXPECT_NEAR(second.at(channel), expected.at(channel), 8);
        EXPECT_NEAR(first.at(channel), second.at(channel), 2);
    }
}

TEST_F(OffscreenRenderBackendSystem, AppliesRepeatMirroredRepeatAndClampToOutOfRangeUvs)
{
    ASSERT_TRUE(activeEngine().setTextureFilteringPreset(panda::rendering::TextureFilteringPreset::Nearest));
    const auto target = activeEngine().getResourceManager().createOffscreenTarget({
        .extent = {32, 32}
    });
    if (!target && target.error().code == panda::ErrorCode::Unsupported)
    {
        GTEST_SKIP() << target.error().message;
    }
    ASSERT_TRUE(target) << target.error().message;
    const auto mesh = createTexturedQuad(activeEngine(), {1.125F, 0.5F}, {2.125F, 0.5F});
    ASSERT_TRUE(mesh) << mesh.error().message;
    const auto stripes = std::array {std::byte {0xff},
                                     std::byte {0x00},
                                     std::byte {0x00},
                                     std::byte {0xff},
                                     std::byte {0x00},
                                     std::byte {0x00},
                                     std::byte {0xff},
                                     std::byte {0xff}};

    for (const auto mode : std::array {panda::resources::TextureAddressMode::Repeat,
                                       panda::resources::TextureAddressMode::MirroredRepeat,
                                       panda::resources::TextureAddressMode::ClampToEdge})
    {
        const auto texture = activeEngine().getResourceManager().createTexture({
            .extent = {2, 1},
            .format = panda::resources::PixelFormat::Rgba8Srgb,
            .usage = panda::resources::TextureUsage::TransferDestination | panda::resources::TextureUsage::Sampled,
            .addressMode = mode
        });
        if (!texture && texture.error().code == panda::ErrorCode::Unsupported)
        {
            GTEST_SKIP() << texture.error().message;
        }
        ASSERT_TRUE(texture) << texture.error().message;
        auto upload = activeEngine().getSubmissionManager().createUploadBatch();
        ASSERT_TRUE(upload.write(*texture, stripes));
        const auto uploaded = upload.submit();
        ASSERT_TRUE(uploaded) << uploaded.error().message;
        const auto view = makeTexturedView(*mesh, *texture);
        ASSERT_TRUE(view) << view.error().message;
        const auto frame = activeEngine().getOffscreenRenderer().beginFrame(*target).and_then([&](auto&& frameScope) {
            return frameScope.render(*view);
        });
        ASSERT_TRUE(frame) << frame.error().message;
        const auto readback = panda::test::rendering::readRenderedImage(activeEngine().getSubmissionManager(),
                                                                        activeEngine().getOffscreenRenderer(),
                                                                        *target,
                                                                        frame->submission->completion);
        ASSERT_TRUE(readback) << readback.error().message;

        const auto left = pixelAt(*readback, 8, 16);
        const auto right = pixelAt(*readback, 24, 16);
        switch (mode)
        {
        case panda::resources::TextureAddressMode::Repeat:
            EXPECT_GT(left.at(0), left.at(2));
            EXPECT_GT(right.at(0), right.at(2));
            break;
        case panda::resources::TextureAddressMode::MirroredRepeat:
            EXPECT_GT(left.at(2), left.at(0));
            EXPECT_GT(right.at(0), right.at(2));
            break;
        case panda::resources::TextureAddressMode::ClampToEdge:
            EXPECT_GT(left.at(2), left.at(0));
            EXPECT_GT(right.at(2), right.at(0));
            break;
        }
    }
}

TEST_F(OffscreenRenderBackendSystem, SelectsSuppliedMipsAndSamplesGeneratedSrgbMipsWhenMinifying)
{
    const auto generatedTarget = activeEngine().getResourceManager().createOffscreenTarget({
        .extent = {32, 32}
    });
    const auto suppliedTarget = activeEngine().getResourceManager().createOffscreenTarget({
        .extent = {32, 32}
    });
    if ((!generatedTarget && generatedTarget.error().code == panda::ErrorCode::Unsupported) ||
        (!suppliedTarget && suppliedTarget.error().code == panda::ErrorCode::Unsupported))
    {
        GTEST_SKIP() << "RGBA8 sRGB offscreen rendering is unavailable";
    }
    ASSERT_TRUE(generatedTarget) << generatedTarget.error().message;
    ASSERT_TRUE(suppliedTarget) << suppliedTarget.error().message;
    const auto mesh = createTexturedQuad(activeEngine());
    if (!mesh && mesh.error().code == panda::ErrorCode::Unsupported)
    {
        GTEST_SKIP() << mesh.error().message;
    }
    ASSERT_TRUE(mesh) << mesh.error().message;

    auto generated = activeEngine().getResourceManager().createTexture({
        .extent = {2, 2},
        .format = panda::resources::PixelFormat::Rgba8Srgb,
        .usage = panda::resources::TextureUsage::TransferDestination | panda::resources::TextureUsage::Sampled,
        .mipPolicy = panda::resources::TextureMipPolicy::Generate
    });
    if (!generated && generated.error().code == panda::ErrorCode::Unsupported)
    {
        GTEST_SKIP() << generated.error().message;
    }
    ASSERT_TRUE(generated) << generated.error().message;
    const auto checker = std::vector<std::byte> {std::byte {0},
                                                 std::byte {0},
                                                 std::byte {0},
                                                 std::byte {255},
                                                 std::byte {255},
                                                 std::byte {255},
                                                 std::byte {255},
                                                 std::byte {255},
                                                 std::byte {255},
                                                 std::byte {255},
                                                 std::byte {255},
                                                 std::byte {255},
                                                 std::byte {0},
                                                 std::byte {0},
                                                 std::byte {0},
                                                 std::byte {255}};
    auto generatedUpload = activeEngine().getSubmissionManager().createUploadBatch();
    ASSERT_TRUE(generatedUpload.write(*generated, checker));
    const auto generatedUploadCompletion = generatedUpload.submit();
    ASSERT_TRUE(generatedUploadCompletion) << generatedUploadCompletion.error().message;
    auto generatedView = makeTexturedView(*mesh, *generated);
    ASSERT_TRUE(generatedView) << generatedView.error().message;
    generatedView->meshes.push_back(generatedView->meshes.front());
    const auto filteredPresets = renderEveryFilteringPreset(activeEngine(), *generatedView, *generatedTarget);
    ASSERT_TRUE(filteredPresets) << filteredPresets.error().message;
    ASSERT_TRUE(activeEngine().setTextureFilteringPreset(panda::rendering::TextureFilteringPreset::Anisotropic8x));
    const auto generatedFrame =
        activeEngine().getOffscreenRenderer().beginFrame(*generatedTarget).and_then([&](auto&& frameScope) {
            return frameScope.render(*generatedView);
        });
    ASSERT_TRUE(generatedFrame) << generatedFrame.error().message;
    EXPECT_LE(generatedFrame->submission->effectiveAnisotropyLimit, 8.0F);
    EXPECT_GE(generatedFrame->submission->effectiveAnisotropyLimit, 1.0F);

    ASSERT_TRUE(activeEngine().setTextureFilteringPreset(panda::rendering::TextureFilteringPreset::Nearest));
    auto supplied = activeEngine().getResourceManager().createTexture({
        .extent = {4, 4},
        .format = panda::resources::PixelFormat::Rgba8Srgb,
        .usage = panda::resources::TextureUsage::TransferDestination | panda::resources::TextureUsage::Sampled,
        .mipPolicy = panda::resources::TextureMipPolicy::Supplied,
        .addressMode = panda::resources::TextureAddressMode::MirroredRepeat
    });
    if (!supplied && supplied.error().code == panda::ErrorCode::Unsupported)
    {
        GTEST_SKIP() << supplied.error().message;
    }
    ASSERT_TRUE(supplied) << supplied.error().message;
    EXPECT_EQ(supplied->getMipLevels(), 3U);
    const auto red = solidTextureBytes({4, 4}, {255, 0, 0, 255});
    const auto green = solidTextureBytes({2, 2}, {0, 255, 0, 255});
    const auto blue = solidTextureBytes({1, 1}, {0, 0, 255, 255});
    auto suppliedUpload = activeEngine().getSubmissionManager().createUploadBatch();
    ASSERT_TRUE(suppliedUpload.write(*supplied, red));
    ASSERT_TRUE(suppliedUpload.write(*supplied,
                                     green,
                                     {
                                         .extent = {2, 2},
                                         .mipLevel = 1
    }));
    ASSERT_TRUE(suppliedUpload.write(*supplied,
                                     blue,
                                     {
                                         .extent = {1, 1},
                                         .mipLevel = 2
    }));
    const auto suppliedUploadCompletion = suppliedUpload.submit();
    ASSERT_TRUE(suppliedUploadCompletion) << suppliedUploadCompletion.error().message;
    auto suppliedView = makeTexturedView(*mesh, *supplied);
    ASSERT_TRUE(suppliedView) << suppliedView.error().message;
    const auto suppliedFrame =
        activeEngine().getOffscreenRenderer().beginFrame(*suppliedTarget).and_then([&](auto&& frameScope) {
            return frameScope.render(*suppliedView);
        });
    ASSERT_TRUE(suppliedFrame) << suppliedFrame.error().message;
    EXPECT_FLOAT_EQ(suppliedFrame->submission->effectiveAnisotropyLimit, 1.0F);

    const auto generatedReadback = panda::test::rendering::readRenderedImage(activeEngine().getSubmissionManager(),
                                                                             activeEngine().getOffscreenRenderer(),
                                                                             *generatedTarget,
                                                                             generatedFrame->submission->completion);
    ASSERT_TRUE(generatedReadback) << generatedReadback.error().message;
    const auto suppliedReadback = panda::test::rendering::readRenderedImage(activeEngine().getSubmissionManager(),
                                                                            activeEngine().getOffscreenRenderer(),
                                                                            *suppliedTarget,
                                                                            suppliedFrame->submission->completion);
    ASSERT_TRUE(suppliedReadback) << suppliedReadback.error().message;
    const auto sampledMipLinear = std::pow(((188.0F / 255.0F) + 0.055F) / 1.055F, 2.4F);
    const auto expectedGray = toByte(encodeSrgb(toneMap(sampledMipLinear)));
    const auto generatedPixel = centerPixel(*generatedReadback);
    EXPECT_NEAR(generatedPixel.at(0), expectedGray, 10);
    EXPECT_NEAR(generatedPixel.at(1), expectedGray, 10);
    EXPECT_NEAR(generatedPixel.at(2), expectedGray, 10);
    EXPECT_EQ(generatedPixel.at(3), 255U);

    const auto suppliedPixel = centerPixel(*suppliedReadback);
    EXPECT_LE(suppliedPixel.at(0), 5U);
    EXPECT_LE(suppliedPixel.at(1), 5U);
    EXPECT_NEAR(suppliedPixel.at(2), toByte(encodeSrgb(toneMap(1.0F))), 10);
    EXPECT_EQ(suppliedPixel.at(3), 255U);
}

TEST_F(OffscreenRenderBackendSystem, AppliesDiffuseAndRoughnessFilteredEnvironmentLighting)
{
    constexpr auto extent = glm::uvec2 {192, 64};
    const auto target = activeEngine().getResourceManager().createOffscreenTarget({.extent = extent});
    if (!target && target.error().code == panda::ErrorCode::Unsupported)
    {
        GTEST_SKIP() << target.error().message;
    }
    ASSERT_TRUE(target) << target.error().message;
    auto environment = panda::test::createEnvironmentLightingFixture(activeEngine());
    if (!environment && environment.error().code == panda::ErrorCode::Unsupported)
    {
        GTEST_SKIP() << environment.error().message;
    }
    ASSERT_TRUE(environment) << environment.error().message;
    auto skybox = panda::test::createSkyboxFixture(activeEngine());
    if (!skybox && skybox.error().code == panda::ErrorCode::Unsupported)
    {
        GTEST_SKIP() << skybox.error().message;
    }
    ASSERT_TRUE(skybox) << skybox.error().message;
    const auto geometry = panda::geometry::createSphereGeometry({.longitudeSegments = 32, .latitudeRings = 16});
    ASSERT_TRUE(geometry) << geometry.error().message;
    const auto sphere = activeEngine().getResourceManager().createMeshForGeometry(*geometry);
    ASSERT_TRUE(sphere) << sphere.error().message;
    auto upload = activeEngine().getSubmissionManager().createUploadBatch();
    ASSERT_TRUE(upload.write(*sphere, *geometry));
    const auto uploaded = upload.submit();
    ASSERT_TRUE(uploaded) << uploaded.error().message;
    const auto uploadStatus =
        activeEngine().getSubmissionManager().waitCompletion(*uploaded, std::chrono::seconds {10});
    ASSERT_TRUE(uploadStatus) << uploadStatus.error().message;
    ASSERT_EQ(*uploadStatus, panda::submission::WaitStatus::Completed);

    const auto camera = panda::rendering::createRenderCamera({
        .position = {0.0F, 0.0F, 3.0F},
        .target = {},
        .up = {0.0F, 1.0F, 0.0F},
        .aspectRatio = 3.0F,
        .lens = panda::rendering::PerspectiveLens {.verticalFieldOfViewRadians = 0.7853982F,
                     .nearPlane = 0.1F,
                     .farPlane = 20.0F}
    });
    ASSERT_TRUE(camera) << camera.error().message;
    auto view = panda::rendering::RenderView {.camera = *camera,
                                              .lights = {},
                                              .meshes = {},
                                              .environment = {},
                                              .skybox = {},
                                              .proceduralDraws = {}};
    view.environment = *environment;
    view.requestedSampleCount = panda::rendering::SampleCount::One;
    const auto& renderer = activeEngine().getOffscreenRenderer();
    const auto renderMaterial = [&](const panda::rendering::EnvironmentLighting& lighting,
                                    float metallic,
                                    float roughness) -> panda::Result<panda::image::Rgba8Image> {
        view.environment = lighting;
        auto draw = panda::rendering::MeshDraw {.mesh = *sphere, .shaderResources = {}};
        draw.material.model = panda::rendering::MaterialModel::Lit;
        draw.material.renderFace = panda::rendering::RenderFace::Both;
        draw.material.metallic = metallic;
        draw.material.roughness = roughness;
        view.meshes = {std::move(draw)};
        const auto frame = renderer.beginFrame(*target).and_then([&](auto&& frameScope) {
            return frameScope.render(view);
        });
        if (!frame)
        {
            return std::unexpected {frame.error()};
        }
        return panda::test::rendering::readRenderedImage(activeEngine().getSubmissionManager(),
                                                         renderer,
                                                         *target,
                                                         frame->submission->completion);
    };
    const auto smoothPixels = renderMaterial(*environment, 1.0F, 0.045F);
    ASSERT_TRUE(smoothPixels) << smoothPixels.error().message;
    const auto roughPixels = renderMaterial(*environment, 1.0F, 0.9F);
    ASSERT_TRUE(roughPixels) << roughPixels.error().message;
    const auto dielectricPixels = renderMaterial(*environment, 0.0F, 0.5F);
    ASSERT_TRUE(dielectricPixels) << dielectricPixels.error().message;
    const auto smoothMetal = centerPixel(*smoothPixels);
    const auto roughMetal = centerPixel(*roughPixels);
    const auto dielectric = centerPixel(*dielectricPixels);
    EXPECT_GT(smoothMetal.at(0), roughMetal.at(0) + 30U);
    const auto smoothShoulder = std::max(pixelAt(*smoothPixels, 91, 32).at(0), pixelAt(*smoothPixels, 101, 32).at(0));
    const auto roughShoulder = std::max(pixelAt(*roughPixels, 91, 32).at(0), pixelAt(*roughPixels, 101, 32).at(0));
    EXPECT_GT(static_cast<int>(smoothMetal.at(0)) - smoothShoulder,
              static_cast<int>(roughMetal.at(0)) - roughShoulder + 30);
    EXPECT_GT(dielectric.at(1), dielectric.at(0) + 40U);

    const auto sampleCountsDiffer = generatedEnvironmentSampleCountsDifferOnAdjacentFace(activeEngine(),
                                                                                         renderer,
                                                                                         *target,
                                                                                         *camera,
                                                                                         environment->diffuseIrradiance,
                                                                                         *sphere);
    ASSERT_TRUE(sampleCountsDiffer) << sampleCountsDiffer.error().message;
    EXPECT_TRUE(*sampleCountsDiffer);

    auto incomplete = panda::rendering::RenderView {.camera = *camera,
                                                    .lights = {},
                                                    .meshes = view.meshes,
                                                    .environment = {},
                                                    .skybox = {},
                                                    .proceduralDraws = {}};
    incomplete.environment = panda::rendering::EnvironmentLighting {.diffuseIrradiance = environment->diffuseIrradiance,
                                                                    .specularRadiance = environment->diffuseIrradiance};
    const auto incompatible = renderer.beginFrame(*target).and_then([&](auto&& frameScope) {
        return frameScope.render(incomplete);
    });
    ASSERT_FALSE(incompatible);
    EXPECT_EQ(incompatible.error().code, panda::ErrorCode::InvalidArgument);

    auto unuploaded = activeEngine().getResourceManager().createTexture({
        .extent = {8, 8},
        .format = panda::resources::PixelFormat::Rgba16Float,
        .usage = panda::resources::TextureUsage::TransferDestination | panda::resources::TextureUsage::Sampled,
        .mipPolicy = panda::resources::TextureMipPolicy::Supplied,
        .type = panda::resources::TextureType::CubeMap
    });
    ASSERT_TRUE(unuploaded) << unuploaded.error().message;
    auto unuploadedSkyboxView = panda::rendering::RenderView {.camera = *camera,
                                                              .lights = {},
                                                              .meshes = {},
                                                              .environment = {},
                                                              .skybox = {},
                                                              .proceduralDraws = {}};
    unuploadedSkyboxView.skybox = *unuploaded;
    const auto unuploadedSkyboxFrame = renderer.beginFrame(*target).and_then([&](auto&& frameScope) {
        return frameScope.render(unuploadedSkyboxView);
    });
    ASSERT_FALSE(unuploadedSkyboxFrame);
    EXPECT_EQ(unuploadedSkyboxFrame.error().code, panda::ErrorCode::InvalidArgument);
    incomplete.environment->specularRadiance = *unuploaded;
    const auto notUploaded = renderer.beginFrame(*target).and_then([&](auto&& frameScope) {
        return frameScope.render(incomplete);
    });
    ASSERT_FALSE(notUploaded);
    EXPECT_EQ(notUploaded.error().code, panda::ErrorCode::InvalidArgument);

    view.environment.reset();
    const auto ambientFrame = renderer.beginFrame(*target).and_then([&](auto&& frameScope) {
        return frameScope.render(view);
    });
    ASSERT_TRUE(ambientFrame) << ambientFrame.error().message;
    const auto ambientPixels = panda::test::rendering::readRenderedImage(activeEngine().getSubmissionManager(),
                                                                         renderer,
                                                                         *target,
                                                                         ambientFrame->submission->completion);
    ASSERT_TRUE(ambientPixels) << ambientPixels.error().message;
    EXPECT_GT(dielectric.at(1), centerPixel(*ambientPixels).at(1) + 40U);

    view.environment = *environment;
    view.skybox = *skybox;
    const auto combinedPixels = renderMaterial(*environment, 0.0F, 0.5F);
    ASSERT_TRUE(combinedPixels) << combinedPixels.error().message;
    EXPECT_EQ(centerPixel(*combinedPixels), dielectric);
    auto backgroundView = panda::rendering::RenderView {.camera = *camera,
                                                        .lights = {},
                                                        .meshes = {},
                                                        .environment = {},
                                                        .skybox = {},
                                                        .proceduralDraws = {}};
    backgroundView.skybox = *skybox;
    const auto backgroundPixels =
        renderOffscreenPixels(activeEngine().getSubmissionManager(), renderer, backgroundView, *target);
    ASSERT_TRUE(backgroundPixels) << backgroundPixels.error().message;
    EXPECT_NE(centerPixel(*combinedPixels), centerPixel(*backgroundPixels));
    const auto weakSkybox = std::weak_ptr {panda::detail::TextureResource::getResource(*skybox)};
    const auto retainedFrame = renderer.beginFrame(*target).and_then([&](auto&& frameScope) {
        return frameScope.render(view);
    });
    ASSERT_TRUE(retainedFrame) << retainedFrame.error().message;
    view.environment.reset();
    view.skybox.reset();
    environment->diffuseIrradiance = panda::resources::Texture {};
    environment->specularRadiance = panda::resources::Texture {};
    *skybox = panda::resources::Texture {};
    EXPECT_FALSE(weakSkybox.expired());
    const auto retainedStatus =
        activeEngine().getSubmissionManager().waitCompletion(retainedFrame->submission->completion,
                                                             std::chrono::seconds {10});
    ASSERT_TRUE(retainedStatus) << retainedStatus.error().message;
    EXPECT_EQ(*retainedStatus, panda::submission::WaitStatus::Completed);
}

TEST_F(OffscreenRenderBackendSystem, ScalesEnvironmentLightingAndOccludesNearbySurfaces)
{
    auto& engine = activeEngine();
    const auto target = engine.getResourceManager().createOffscreenTarget({
        .extent = {128, 128}
    });
    if (hasUnsupportedError(target))
    {
        GTEST_SKIP() << target.error().message;
    }
    ASSERT_TRUE(target) << target.error().message;
    auto environment = panda::test::createEnvironmentLightingFixture(engine);
    if (hasUnsupportedError(environment))
    {
        GTEST_SKIP() << environment.error().message;
    }
    ASSERT_TRUE(environment) << environment.error().message;
    auto skybox = panda::test::createSkyboxFixture(engine);
    if (hasUnsupportedError(skybox))
    {
        GTEST_SKIP() << skybox.error().message;
    }
    ASSERT_TRUE(skybox) << skybox.error().message;
    const auto quad = createTexturedQuad(engine);
    if (hasUnsupportedError(quad))
    {
        GTEST_SKIP() << quad.error().message;
    }
    ASSERT_TRUE(quad) << quad.error().message;
    const auto camera = makeSkyboxCamera({0.0F, 0.0F, 3.0F}, {});
    ASSERT_TRUE(camera) << camera.error().message;

    auto surface = panda::rendering::MeshDraw {.mesh = *quad, .shaderResources = {}};
    surface.material.renderFace = panda::rendering::RenderFace::Both;
    surface.material.roughness = 1.0F;
    auto view = panda::rendering::RenderView {.camera = *camera,
                                              .lights = {},
                                              .meshes = {surface},
                                              .environment = *environment,
                                              .skybox = {},
                                              .proceduralDraws = {}};
    view.requestedSampleCount = panda::rendering::SampleCount::One;
    const auto& renderer = engine.getOffscreenRenderer();
    const auto fullIntensity = renderOffscreenPixels(activeEngine().getSubmissionManager(), renderer, view, *target);
    ASSERT_TRUE(fullIntensity) << fullIntensity.error().message;

    view.environmentIntensity = 0.0F;
    const auto disabledEnvironment =
        renderOffscreenPixels(activeEngine().getSubmissionManager(), renderer, view, *target);
    ASSERT_TRUE(disabledEnvironment) << disabledEnvironment.error().message;
    EXPECT_LE(centerPixel(*disabledEnvironment).at(1), 5U);

    view.lights = {
        panda::rendering::DirectionalLight {.direction = {0.0F, 0.0F, -1.0F},
                                            .settings = {.intensity = 2.0F, .shadow = {}}}
    };
    const auto directOnly = renderOffscreenPixels(activeEngine().getSubmissionManager(), renderer, view, *target);
    ASSERT_TRUE(directOnly) << directOnly.error().message;
    EXPECT_GT(centerPixel(*directOnly).at(1), centerPixel(*disabledEnvironment).at(1) + 30U);

    view.meshes.clear();
    view.lights.clear();
    view.skybox = *skybox;
    const auto skyboxWithoutEnvironment =
        renderOffscreenPixels(activeEngine().getSubmissionManager(), renderer, view, *target);
    ASSERT_TRUE(skyboxWithoutEnvironment) << skyboxWithoutEnvironment.error().message;
    view.environmentIntensity = 3.0F;
    const auto skyboxWithEnvironment =
        renderOffscreenPixels(activeEngine().getSubmissionManager(), renderer, view, *target);
    ASSERT_TRUE(skyboxWithEnvironment) << skyboxWithEnvironment.error().message;
    EXPECT_EQ(centerPixel(*skyboxWithoutEnvironment), centerPixel(*skyboxWithEnvironment));

    view.meshes = {surface};
    view.skybox.reset();
    view.environmentIntensity = 1.0F;
    const auto alone = renderOffscreenPixels(activeEngine().getSubmissionManager(), renderer, view, *target);
    ASSERT_TRUE(alone) << alone.error().message;

    auto occluder = surface;
    occluder.instances.front().modelMatrix = glm::translate(glm::mat4 {1.0F}, glm::vec3 {0.34F, 0.0F, 0.15F}) *
                                             glm::scale(glm::mat4 {1.0F}, glm::vec3 {0.3F, 0.3F, 1.0F});
    view.meshes.push_back(occluder);
    const auto inContact = renderOffscreenPixels(activeEngine().getSubmissionManager(), renderer, view, *target);
    ASSERT_TRUE(inContact) << inContact.error().message;
    EXPECT_GT(pixelAt(*alone, 65, 64).at(1), pixelAt(*inContact, 65, 64).at(1) + 5U);
    EXPECT_NEAR(pixelAt(*alone, 38, 64).at(1), pixelAt(*inContact, 38, 64).at(1), 3);

    view.screenSpaceOcclusionEnabled = false;
    const auto withoutScreenSpaceOcclusion =
        renderOffscreenPixels(activeEngine().getSubmissionManager(), renderer, view, *target);
    ASSERT_TRUE(withoutScreenSpaceOcclusion) << withoutScreenSpaceOcclusion.error().message;
    EXPECT_GT(pixelAt(*withoutScreenSpaceOcclusion, 65, 64).at(1), pixelAt(*inContact, 65, 64).at(1) + 5U);
    view.screenSpaceOcclusionEnabled = true;

    auto occlusionTexture = engine.getResourceManager().createTexture({
        .extent = {1, 1},
        .format = panda::resources::PixelFormat::Rgba8Unorm,
        .usage = panda::resources::TextureUsage::TransferDestination | panda::resources::TextureUsage::Sampled,
        .mipPolicy = panda::resources::TextureMipPolicy::SingleLevel
    });
    ASSERT_TRUE(occlusionTexture) << occlusionTexture.error().message;
    constexpr auto occlusionPixel = std::array<std::uint8_t, 4> {128U, 255U, 255U, 255U};
    auto textureUpload = engine.getSubmissionManager().createUploadBatch();
    ASSERT_TRUE(textureUpload.write(*occlusionTexture, std::as_bytes(std::span {occlusionPixel})));
    const auto textureCompletion = textureUpload.submit();
    ASSERT_TRUE(textureCompletion) << textureCompletion.error().message;
    const auto textureStatus =
        engine.getSubmissionManager().waitCompletion(*textureCompletion, std::chrono::seconds {10});
    ASSERT_TRUE(textureStatus) << textureStatus.error().message;
    ASSERT_EQ(*textureStatus, panda::submission::WaitStatus::Completed);

    auto mappedSurface = surface;
    mappedSurface.material.occlusionTexture = *occlusionTexture;
    mappedSurface.material.occlusionStrength = 0.5F;
    view.meshes = {std::move(mappedSurface), occluder};
    const auto materialAndScreenOcclusion =
        renderOffscreenPixels(activeEngine().getSubmissionManager(), renderer, view, *target);
    ASSERT_TRUE(materialAndScreenOcclusion) << materialAndScreenOcclusion.error().message;
    EXPECT_GT(pixelAt(*inContact, 65, 64).at(1), pixelAt(*materialAndScreenOcclusion, 65, 64).at(1) + 5U);
    view.screenSpaceOcclusionEnabled = false;
    const auto materialOcclusionWithoutScreenSpace =
        renderOffscreenPixels(activeEngine().getSubmissionManager(), renderer, view, *target);
    ASSERT_TRUE(materialOcclusionWithoutScreenSpace) << materialOcclusionWithoutScreenSpace.error().message;
    EXPECT_GT(pixelAt(*withoutScreenSpaceOcclusion, 65, 64).at(1),
              pixelAt(*materialOcclusionWithoutScreenSpace, 65, 64).at(1) + 5U);
}

TEST_F(OffscreenRenderBackendSystem, RendersSkyboxAndSolidBackgroundForEmptyViews)
{
    constexpr auto extent = glm::uvec2 {64, 64};
    const auto target = activeEngine().getResourceManager().createOffscreenTarget({.extent = extent});
    if (!target && target.error().code == panda::ErrorCode::Unsupported)
    {
        GTEST_SKIP() << target.error().message;
    }
    ASSERT_TRUE(target) << target.error().message;
    const auto skybox = panda::test::createSkyboxFixture(activeEngine());
    if (!skybox && skybox.error().code == panda::ErrorCode::Unsupported)
    {
        GTEST_SKIP() << skybox.error().message;
    }
    ASSERT_TRUE(skybox) << skybox.error().message;
    const auto camera = makeSkyboxCamera({0.0F, 0.0F, 3.0F}, {});
    ASSERT_TRUE(camera) << camera.error().message;
    auto view = panda::rendering::RenderView {.camera = *camera,
                                              .lights = {},
                                              .meshes = {},
                                              .environment = {},
                                              .skybox = {},
                                              .proceduralDraws = {}};
    view.skybox = *skybox;
    const auto& renderer = activeEngine().getOffscreenRenderer();
    const auto frame = renderer.beginFrame(*target).and_then([&](auto&& frameScope) {
        return frameScope.render(view);
    });
    ASSERT_TRUE(frame) << frame.error().message;
    EXPECT_EQ(frame->submission->effectiveSampleCount, panda::rendering::SampleCount::One);
    const auto pixels = panda::test::rendering::readRenderedImage(activeEngine().getSubmissionManager(),
                                                                  renderer,
                                                                  *target,
                                                                  frame->submission->completion);
    ASSERT_TRUE(pixels) << pixels.error().message;
    const auto center = centerPixel(*pixels);
    const auto expectedChannel = toByte(encodeSrgb(toneMap(1.0F)));
    EXPECT_NEAR(center.at(0), expectedChannel, 3);
    EXPECT_LE(center.at(1), 3U);
    EXPECT_NEAR(center.at(2), expectedChannel, 3);
    EXPECT_EQ(center.at(3), 255U);
    const auto distantCamera = makeSkyboxCamera({0.0F, 0.0F, 3.0F}, {}, 10'000'000.0F);
    ASSERT_TRUE(distantCamera) << distantCamera.error().message;
    view.camera = *distantCamera;
    const auto distantPixels = renderOffscreenPixels(activeEngine().getSubmissionManager(), renderer, view, *target);
    ASSERT_TRUE(distantPixels) << distantPixels.error().message;
    EXPECT_EQ(centerPixel(*distantPixels), center);
    view.skybox.reset();
    const auto solidPixels = renderOffscreenPixels(activeEngine().getSubmissionManager(), renderer, view, *target);
    ASSERT_TRUE(solidPixels) << solidPixels.error().message;
    EXPECT_NE(centerPixel(*solidPixels), center);
}

TEST_F(OffscreenRenderBackendSystem, SkyboxUsesCameraRotationButIgnoresTranslation)
{
    constexpr auto extent = glm::uvec2 {64, 64};
    const auto target = activeEngine().getResourceManager().createOffscreenTarget({.extent = extent});
    if (!target && target.error().code == panda::ErrorCode::Unsupported)
    {
        GTEST_SKIP() << target.error().message;
    }
    ASSERT_TRUE(target) << target.error().message;
    const auto skybox = panda::test::createSkyboxFixture(activeEngine());
    ASSERT_TRUE(skybox) << skybox.error().message;
    const auto camera = makeSkyboxCamera({0.0F, 0.0F, 3.0F}, {});
    ASSERT_TRUE(camera) << camera.error().message;
    auto view = panda::rendering::RenderView {.camera = *camera,
                                              .lights = {},
                                              .meshes = {},
                                              .environment = {},
                                              .skybox = {},
                                              .proceduralDraws = {}};
    view.skybox = *skybox;
    const auto& renderer = activeEngine().getOffscreenRenderer();
    const auto original = renderOffscreenPixels(activeEngine().getSubmissionManager(), renderer, view, *target);
    ASSERT_TRUE(original) << original.error().message;
    const auto center = centerPixel(*original);
    const auto translatedCamera = makeSkyboxCamera({4.0F, 2.0F, 6.0F}, {4.0F, 2.0F, 5.0F});
    ASSERT_TRUE(translatedCamera) << translatedCamera.error().message;
    view.camera = *translatedCamera;
    const auto translatedPixels = renderOffscreenPixels(activeEngine().getSubmissionManager(), renderer, view, *target);
    ASSERT_TRUE(translatedPixels) << translatedPixels.error().message;
    EXPECT_EQ(centerPixel(*translatedPixels), center);

    const auto rotatedCamera = makeSkyboxCamera({0.0F, 0.0F, 3.0F}, {3.0F, 0.0F, 3.0F});
    ASSERT_TRUE(rotatedCamera) << rotatedCamera.error().message;
    view.camera = *rotatedCamera;
    const auto rotatedPixels = renderOffscreenPixels(activeEngine().getSubmissionManager(), renderer, view, *target);
    ASSERT_TRUE(rotatedPixels) << rotatedPixels.error().message;
    const auto rotatedCenter = centerPixel(*rotatedPixels);
    EXPECT_NE(rotatedCenter, center);
}

TEST_F(OffscreenRenderBackendSystem, RejectsIncompatibleSkyboxTexture)
{
    const auto target = activeEngine().getResourceManager().createOffscreenTarget({
        .extent = {16, 16}
    });
    if (!target && target.error().code == panda::ErrorCode::Unsupported)
    {
        GTEST_SKIP() << target.error().message;
    }
    ASSERT_TRUE(target) << target.error().message;
    const auto incompatible = activeEngine().getResourceManager().createTexture({
        .extent = {1, 1},
        .format = panda::resources::PixelFormat::Rgba8Unorm,
        .usage = panda::resources::TextureUsage::TransferDestination | panda::resources::TextureUsage::Sampled
    });
    if (!incompatible && incompatible.error().code == panda::ErrorCode::Unsupported)
    {
        GTEST_SKIP() << incompatible.error().message;
    }
    ASSERT_TRUE(incompatible) << incompatible.error().message;
    auto view = panda::rendering::RenderView {};
    view.skybox = *incompatible;
    const auto rejected = activeEngine().getOffscreenRenderer().beginFrame(*target).and_then([&](auto&& frameScope) {
        return frameScope.render(view);
    });
    ASSERT_FALSE(rejected);
    EXPECT_EQ(rejected.error().code, panda::ErrorCode::InvalidArgument);
}

TEST_F(OffscreenRenderBackendSystem, ValidatesTargetExtentOwnershipAndLifetime)
{
    const auto zeroExtent = activeEngine().getResourceManager().createOffscreenTarget({
        .extent = {0, 32}
    });
    ASSERT_FALSE(zeroExtent);
    EXPECT_EQ(zeroExtent.error().code, panda::ErrorCode::InvalidArgument);

    auto emptyTarget = panda::rendering::OffscreenTarget {};
    EXPECT_FALSE(emptyTarget.isValid());
    EXPECT_EQ(emptyTarget.getExtent(), glm::uvec2 {});
    EXPECT_FALSE(emptyTarget.isValid());
    const auto emptyReadback = panda::test::rendering::readRenderedImage(activeEngine().getSubmissionManager(),
                                                                         activeEngine().getOffscreenRenderer(),
                                                                         emptyTarget,
                                                                         {});
    ASSERT_FALSE(emptyReadback);
    EXPECT_EQ(emptyReadback.error().code, panda::ErrorCode::InvalidArgument);

    auto other = panda::Engine::create();
    ASSERT_TRUE(other);
    auto foreignTarget = other->getResourceManager().createOffscreenTarget({
        .extent = {16, 16}
    });
    if (!foreignTarget && foreignTarget.error().code == panda::ErrorCode::Unsupported)
    {
        GTEST_SKIP() << foreignTarget.error().message;
    }
    ASSERT_TRUE(foreignTarget) << foreignTarget.error().message;
    const auto foreignRender =
        activeEngine().getOffscreenRenderer().beginFrame(*foreignTarget).and_then([&](auto&& frameScope) {
            return frameScope.render(panda::rendering::RenderView {});
        });
    ASSERT_FALSE(foreignRender);
    EXPECT_EQ(foreignRender.error().code, panda::ErrorCode::InvalidArgument);
    const auto foreignReadback = panda::test::rendering::readRenderedImage(activeEngine().getSubmissionManager(),
                                                                           activeEngine().getOffscreenRenderer(),
                                                                           *foreignTarget,
                                                                           {});
    ASSERT_FALSE(foreignReadback);
    EXPECT_EQ(foreignReadback.error().code, panda::ErrorCode::InvalidArgument);
    const auto foreignFrame = other->getOffscreenRenderer().beginFrame(*foreignTarget).and_then([&](auto&& frameScope) {
        return frameScope.render(panda::rendering::RenderView {});
    });
    ASSERT_TRUE(foreignFrame) << foreignFrame.error().message;

    auto target = activeEngine().getResourceManager().createOffscreenTarget({
        .extent = {16, 16}
    });
    ASSERT_TRUE(target) << target.error().message;
    const auto targetExtent = glm::uvec2 {16, 16};
    EXPECT_EQ(target->getExtent(), targetExtent);

    const auto unrenderedReadback = panda::test::rendering::readRenderedImage(activeEngine().getSubmissionManager(),
                                                                              activeEngine().getOffscreenRenderer(),
                                                                              *target,
                                                                              {});
    ASSERT_FALSE(unrenderedReadback);
    EXPECT_EQ(unrenderedReadback.error().code, panda::ErrorCode::InvalidArgument);
    auto invalidView = panda::rendering::RenderView {};
    invalidView.camera.viewProjection = glm::mat4 {0.0F};
    const auto invalidFrame =
        activeEngine().getOffscreenRenderer().beginFrame(*target).and_then([&](auto&& frameScope) {
            return frameScope.render(invalidView);
        });
    ASSERT_FALSE(invalidFrame);
    EXPECT_EQ(invalidFrame.error().code, panda::ErrorCode::InvalidArgument);

    const auto weak = std::weak_ptr {panda::detail::OffscreenTargetResource::getResource(*target)};
    auto copiedTarget = *target;
    auto assignedTarget = panda::rendering::OffscreenTarget {};
    assignedTarget = copiedTarget;
    EXPECT_EQ(copiedTarget, *target);
    EXPECT_EQ(std::hash<panda::rendering::OffscreenTarget> {}(copiedTarget),
              std::hash<panda::rendering::OffscreenTarget> {}(*target));
    auto movedTarget = std::move(copiedTarget);
    EXPECT_EQ(movedTarget, assignedTarget);
    // The public owner deliberately supports querying its moved-from state.
    // NOLINTNEXTLINE(bugprone-use-after-move,clang-analyzer-cplusplus.Move,hicpp-invalid-access-moved)
    EXPECT_FALSE(copiedTarget.isValid());
    const auto frame = activeEngine().getOffscreenRenderer().beginFrame(*target).and_then([&](auto&& frameScope) {
        return frameScope.render(panda::rendering::RenderView {});
    });
    ASSERT_TRUE(frame) << frame.error().message;
    const auto foreignCompletionReadback =
        panda::test::rendering::readRenderedImage(activeEngine().getSubmissionManager(),
                                                  activeEngine().getOffscreenRenderer(),
                                                  *target,
                                                  foreignFrame->submission->completion);
    ASSERT_FALSE(foreignCompletionReadback);
    EXPECT_EQ(foreignCompletionReadback.error().code, panda::ErrorCode::InvalidArgument);
    *target = panda::rendering::OffscreenTarget {};
    EXPECT_EQ(*target, panda::rendering::OffscreenTarget {});
    EXPECT_FALSE(weak.expired());
    movedTarget = panda::rendering::OffscreenTarget {};
    EXPECT_FALSE(movedTarget.isValid());
    EXPECT_EQ(movedTarget, panda::rendering::OffscreenTarget {});
    EXPECT_EQ(std::hash<panda::rendering::OffscreenTarget> {}(movedTarget),
              std::hash<panda::rendering::OffscreenTarget> {}(panda::rendering::OffscreenTarget {}));
    assignedTarget = panda::rendering::OffscreenTarget {};
    EXPECT_EQ(assignedTarget, panda::rendering::OffscreenTarget {});
    EXPECT_FALSE(weak.expired());
    const auto waited =
        activeEngine().getSubmissionManager().waitCompletion(frame->submission->completion, std::chrono::seconds {10});
    ASSERT_TRUE(waited) << waited.error().message;
    EXPECT_EQ(*waited, panda::submission::WaitStatus::Completed);
    context.reset();
    EXPECT_TRUE(weak.expired());
}

TEST_F(OffscreenRenderBackendSystem, ReadbackRequestRetainsItsCopyUntilReceivedOrCompleted)
{
    auto target = panda::expect(activeEngine().getResourceManager().createOffscreenTarget({
                                    .extent = {16, 16}
    }),
                                "Create readback target");
    const auto frame = activeEngine().getOffscreenRenderer().beginFrame(target).and_then([&](auto&& scope) {
        return scope.render(panda::rendering::RenderView {});
    });
    ASSERT_TRUE(frame) << frame.error().message;

    auto request = activeEngine().getOffscreenRenderer().beginReadback(target, frame->submission->completion);
    ASSERT_TRUE(request) << request.error().message;
    const auto completion = request->getCompletionPoint();
    EXPECT_TRUE(completion.isValid());
    const auto blocked = activeEngine().getOffscreenRenderer().beginReadback(target, frame->submission->completion);
    ASSERT_FALSE(blocked);
    EXPECT_EQ(blocked.error().code, panda::ErrorCode::ResourcesInUse);

    const auto waited = activeEngine().getSubmissionManager().waitCompletion(completion, std::chrono::seconds {10});
    ASSERT_TRUE(waited) << waited.error().message;
    ASSERT_EQ(*waited, panda::submission::WaitStatus::Completed);
    const auto image = request->tryRead();
    ASSERT_TRUE(image) << image.error().message;
    ASSERT_TRUE(*image);
    const auto expectedExtent = glm::uvec2 {16, 16};
    EXPECT_EQ((**image).extent, expectedExtent);
    const auto consumed = request->tryRead();
    ASSERT_FALSE(consumed);
    EXPECT_EQ(consumed.error().code, panda::ErrorCode::InvalidArgument);
    EXPECT_TRUE(request->getCompletionPoint().isValid());

    auto abandonedCompletion = panda::submission::CompletionPoint {};
    {
        auto abandoned = activeEngine().getOffscreenRenderer().beginReadback(target, frame->submission->completion);
        ASSERT_TRUE(abandoned) << abandoned.error().message;
        abandonedCompletion = abandoned->getCompletionPoint();
    }
    auto retry = activeEngine().getOffscreenRenderer().beginReadback(target, frame->submission->completion);
    if (!retry)
    {
        EXPECT_EQ(retry.error().code, panda::ErrorCode::ResourcesInUse);
        const auto abandonedWait =
            activeEngine().getSubmissionManager().waitCompletion(abandonedCompletion, std::chrono::seconds {10});
        ASSERT_TRUE(abandonedWait) << abandonedWait.error().message;
        ASSERT_EQ(*abandonedWait, panda::submission::WaitStatus::Completed);
        retry = activeEngine().getOffscreenRenderer().beginReadback(target, frame->submission->completion);
    }
    ASSERT_TRUE(retry) << retry.error().message;
    auto movedRequest = std::move(*retry);
    const auto retryCompletion = movedRequest.getCompletionPoint();
    const auto retryWaited =
        activeEngine().getSubmissionManager().waitCompletion(retryCompletion, std::chrono::seconds {10});
    ASSERT_TRUE(retryWaited) << retryWaited.error().message;
    ASSERT_EQ(*retryWaited, panda::submission::WaitStatus::Completed);
    const auto retriedImage = movedRequest.tryRead();
    ASSERT_TRUE(retriedImage) << retriedImage.error().message;
    ASSERT_TRUE(*retriedImage);
}
