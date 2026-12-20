#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <glm/ext/vector_float4.hpp>
#include <glm/ext/vector_uint2.hpp>
#include <glm/trigonometric.hpp>
#include <panda/Engine.hpp>
#include <panda/Error.hpp>
#include <panda/compute/ComputeBatch.hpp>
#include <panda/compute/ComputeManager.hpp>
#include <panda/compute/ComputeProgram.hpp>
#include <panda/compute/ComputeResources.hpp>
#include <panda/diagnostics/Assert.hpp>
#include <panda/rendering/Camera.hpp>
#include <panda/rendering/GraphicsProgram.hpp>
#include <panda/rendering/OffscreenTarget.hpp>
#include <panda/rendering/RenderView.hpp>
#include <panda/rendering/ShaderResources.hpp>
#include <panda/resources/Buffer.hpp>
#include <panda/resources/BufferRange.hpp>
#include <panda/submission/CompletionPoint.hpp>
#include <panda/submission/UploadBatch.hpp>
#include <span>
#include <string>
#include <string_view>
#include <test/compute_shader/ShaderResources.hpp>
#include <tuple>
#include <utility>
#include <vector>

namespace
{
auto createCamera() -> panda::Result<panda::rendering::RenderCamera>
{
    return panda::rendering::createRenderCamera({
        .position = {0.0F, 0.0F, 3.0F},
        .target = {},
        .up = {0.0F, 1.0F, 0.0F},
        .aspectRatio = 1.0F,
        .lens = panda::rendering::PerspectiveLens {.verticalFieldOfViewRadians = glm::radians(60.0F),
                     .nearPlane = 0.1F,
                     .farPlane = 20.0F}
    });
}

auto createComputeProgram(const panda::Engine& engine) -> panda::compute::ComputeProgram
{
    const auto shader =
        panda::expect(test::compute_shader::findShader("fixtures/shaders/compute_write.comp"), "Find compute shader");
    return panda::expect(engine.getResourceManager().createComputeProgram({
                             .compute = {.words = shader.words, .label = shader.key}
    }),
                         "Create compute program");
}

auto createRenderProgram(const panda::Engine& engine) -> panda::rendering::GraphicsProgram
{
    const auto vertex =
        panda::expect(test::compute_shader::findShader("fixtures/shaders/compute_read.vert"), "Find vertex shader");
    const auto fragment =
        panda::expect(test::compute_shader::findShader("fixtures/shaders/compute_read.frag"), "Find fragment shader");
    return panda::expect(engine.getResourceManager().createGraphicsProgram({
                             .vertex = {.words = vertex.words,   .label = vertex.key  },
                             .fragment = {.words = fragment.words, .label = fragment.key},
                             .vertexInput = panda::rendering::ShaderVertexInput::Procedural,
                             .shadow = panda::rendering::ShaderShadowMode::None
    }),
                         "Create render program");
}

auto createBuffer(const panda::Engine& engine) -> panda::resources::Buffer
{
    return panda::expect(
        engine.getResourceManager().createBuffer(
            {.sizeBytes = sizeof(glm::vec4),
             .usage = panda::resources::BufferUsage::Storage | panda::resources::BufferUsage::TransferDestination}),
        "Create storage buffer");
}

auto createComputeResources(const panda::resources::Buffer& buffer,
                            std::string name,
                            std::uint64_t size,
                            std::uint64_t offset = 0) -> panda::compute::ComputeResources
{
    return panda::compute::ComputeResources {std::vector {
        panda::compute::ComputeBufferBinding {.name = std::move(name),
                                              .range = {.buffer = buffer, .offsetBytes = offset, .sizeBytes = size}}}};
}

void uploadInitialColor(const panda::Engine& engine, const panda::resources::Buffer& buffer)
{
    const auto initialColor = glm::vec4 {0.9F, 0.05F, 0.05F, 1.0F};
    auto upload = engine.getSubmissionManager().createUploadBatch();
    panda::expect(upload.write(buffer, 0, std::as_bytes(std::span {&initialColor, std::size_t {1}})),
                  "Upload initial color");
    std::ignore = panda::expect(upload.submit(), "Submit initial upload");
}

void expectNoDispatchRejected(panda::compute::ComputeBatch& batch)
{
    const auto noDispatch = batch.submit();
    ASSERT_FALSE(noDispatch);
    EXPECT_EQ(noDispatch.error().code, panda::ErrorCode::InvalidArgument);
}

void expectMissingPushConstantsRejected(panda::compute::ComputeBatch& batch)
{
    const auto missingPushConstants = batch.dispatch(1, 1, 1);
    ASSERT_FALSE(missingPushConstants);
    EXPECT_EQ(missingPushConstants.error().code, panda::ErrorCode::InvalidArgument);
}

void setPushConstantsAndSubmit(panda::compute::ComputeBatch& batch, const glm::vec4& color)
{
    ASSERT_TRUE(batch.setPushConstants(std::as_bytes(std::span {&color, std::size_t {1}})));
    ASSERT_TRUE(batch.dispatch(1, 1, 1));
    ASSERT_TRUE(batch.submit());
}

void verifyMissingWorkAndPushConstants(const panda::Engine& engine,
                                       const panda::compute::ComputeProgram& program,
                                       const panda::compute::ComputeResources& resources)
{
    auto batch = engine.getComputeManager().createBatch(program, resources);
    ASSERT_TRUE(batch) << batch.error().message;
    expectNoDispatchRejected(*batch);
    expectMissingPushConstantsRejected(*batch);
    const auto initialColor = glm::vec4 {0.9F, 0.05F, 0.05F, 1.0F};
    setPushConstantsAndSubmit(*batch, initialColor);
}

void expectInvalidDispatchRejected(panda::compute::ComputeBatch& batch)
{
    const auto invalidDispatch = batch.dispatch(0, 1, 1);
    ASSERT_FALSE(invalidDispatch);
    EXPECT_EQ(invalidDispatch.error().code, panda::ErrorCode::InvalidArgument);
}

void verifyInvalidDispatch(const panda::Engine& engine,
                           const panda::compute::ComputeProgram& program,
                           const panda::resources::Buffer& buffer)
{
    const auto resources = createComputeResources(buffer, "computeResult", buffer.getSizeBytes());
    const auto writeColor = glm::vec4 {0.1F, 0.8F, 0.2F, 1.0F};
    auto batch = engine.getComputeManager().createBatch(program, resources);
    ASSERT_TRUE(batch) << batch.error().message;
    ASSERT_TRUE(batch->setPushConstants(std::as_bytes(std::span {&writeColor, std::size_t {1}})));
    expectInvalidDispatchRejected(*batch);
    ASSERT_TRUE(batch->dispatch(1, 1, 1));
    ASSERT_TRUE(batch->submit());
}

void verifyInvalidBindingName(const panda::Engine& engine,
                              const panda::compute::ComputeProgram& program,
                              const panda::resources::Buffer& buffer)
{
    const auto wrongName = createComputeResources(buffer, "wrongName", buffer.getSizeBytes());
    const auto missingBinding = engine.getComputeManager().createBatch(program, wrongName);
    ASSERT_FALSE(missingBinding);
    EXPECT_EQ(missingBinding.error().code, panda::ErrorCode::InvalidArgument);
}

void verifyRejectedResource(const panda::Engine& engine,
                            const panda::compute::ComputeProgram& program,
                            const panda::compute::ComputeResources& resources,
                            std::string_view errorMessage)
{
    const auto rejected = engine.getComputeManager().createBatch(program, resources);
    ASSERT_FALSE(rejected);
    EXPECT_EQ(rejected.error().code, panda::ErrorCode::InvalidArgument);
    EXPECT_EQ(rejected.error().message, errorMessage);
}

void verifyInvalidBufferRanges(const panda::Engine& engine,
                               const panda::compute::ComputeProgram& program,
                               const panda::resources::Buffer& buffer)
{
    const auto emptyBuffer =
        createComputeResources(panda::resources::Buffer {}, "computeResult", buffer.getSizeBytes());
    verifyRejectedResource(engine, program, emptyBuffer, "Compute binding needs a valid buffer");

    const auto emptyRange = createComputeResources(buffer, "computeResult", 0);
    verifyRejectedResource(engine, program, emptyRange, "Compute storage buffer range is invalid");

    const auto outOfBoundsRange = createComputeResources(buffer, "computeResult", 1, buffer.getSizeBytes());
    verifyRejectedResource(engine, program, outOfBoundsRange, "Compute storage buffer range is invalid");
}

void verifyForeignBuffer(const panda::Engine& engine, const panda::compute::ComputeProgram& program)
{
    auto otherEngine = panda::Engine::create({.applicationName = "Panda foreign compute buffer test"});
    ASSERT_TRUE(otherEngine) << otherEngine.error().message;
    const auto foreignBuffer = createBuffer(*otherEngine);
    const auto resources = createComputeResources(foreignBuffer, "computeResult", foreignBuffer.getSizeBytes());
    verifyRejectedResource(engine, program, resources, "Compute binding needs an available same-Engine storage buffer");
}

void verifyUnsupportedComputeDescriptor(const panda::Engine& engine)
{
    const auto vertexShader = panda::expect(test::compute_shader::findShader("fixtures/shaders/compute_read.vert"),
                                            "Find vertex shader for compute stage validation");
    const auto wrongStage = engine.getResourceManager().createComputeProgram({
        .compute = {.words = vertexShader.words, .label = vertexShader.key}
    });
    ASSERT_FALSE(wrongStage);
    EXPECT_EQ(wrongStage.error().code, panda::ErrorCode::InvalidArgument);

    const auto shader = panda::expect(test::compute_shader::findShader("fixtures/shaders/compute_invalid_sampler.comp"),
                                      "Find unsupported compute shader");
    const auto program = engine.getResourceManager().createComputeProgram({
        .compute = {.words = shader.words, .label = shader.key}
    });
    ASSERT_FALSE(program);
    EXPECT_EQ(program.error().code, panda::ErrorCode::Unsupported);
}

void verifyRejectedBatches(const panda::Engine& engine,
                           const panda::compute::ComputeProgram& program,
                           const panda::resources::Buffer& buffer)
{
    const auto resources = createComputeResources(buffer, "computeResult", buffer.getSizeBytes());
    verifyMissingWorkAndPushConstants(engine, program, resources);
    verifyInvalidDispatch(engine, program, buffer);
    verifyInvalidBindingName(engine, program, buffer);
}

auto submitComputeWrite(const panda::Engine& engine, const panda::resources::Buffer& buffer)
    -> panda::submission::CompletionPoint
{
    const auto program = createComputeProgram(engine);
    const auto resources = createComputeResources(buffer, "computeResult", buffer.getSizeBytes());
    const auto outputColor = glm::vec4 {0.0F, 1.0F, 0.0F, 1.0F};
    auto batch = panda::expect(engine.getComputeManager().createBatch(program, resources), "Create compute batch");
    panda::expect(batch.setPushConstants(std::as_bytes(std::span {&outputColor, std::size_t {1}})),
                  "Set compute push constants");
    panda::expect(batch.dispatch(1, 1, 1), "Record compute dispatch");
    return panda::expect(batch.submit(), "Submit compute write");
}

auto submitAndReleaseComputeOwners(const panda::Engine& engine) -> panda::submission::CompletionPoint
{
    const auto buffer = createBuffer(engine);
    return submitComputeWrite(engine, buffer);
}

auto createView(const panda::Engine& engine, const panda::resources::Buffer& buffer) -> panda::rendering::RenderView
{
    const auto camera = panda::expect(createCamera(), "Create camera");
    const auto program = createRenderProgram(engine);
    const auto resources = panda::rendering::ShaderResources {std::vector {panda::rendering::ShaderResourceBinding {
        .name = "computeResult",
        .resource = panda::resources::BufferRange {.buffer = buffer, .sizeBytes = buffer.getSizeBytes()}}}};
    return {.camera = camera,
            .lights = {},
            .meshes = {},
            .environment = {},
            .skybox = {},
            .proceduralDraws = {
                {.shaderProgram = program, .shaderResources = resources, .vertexCount = 3, .instanceCount = 1}}};
}

auto readbackCenter(const panda::Engine& engine, const panda::rendering::RenderView& view)
    -> std::array<std::uint8_t, 4>
{
    constexpr auto targetExtent = glm::uvec2 {24, 24};
    const auto target = panda::expect(engine.getResourceManager().createOffscreenTarget({.extent = targetExtent}),
                                      "Create offscreen target");
    const auto frame = panda::expect(engine.getOffscreenRenderer().beginFrame(target).and_then([&](auto&& scope) {
        return scope.render(view);
    }),
                                     "Render compute output");
    auto request = panda::expect(engine.getOffscreenRenderer().beginReadback(target, frame.submission->completion),
                                 "Begin compute readback");
    const auto waited = panda::expect(
        engine.getSubmissionManager().waitCompletion(request.getCompletionPoint(), std::chrono::seconds {10}),
        "Wait for compute readback");
    panda::expect(waited == panda::submission::WaitStatus::Completed, "Compute readback did not complete");
    auto maybeImage = panda::expect(request.tryRead(), "Read compute output");
    const auto& image = panda::expect(maybeImage, "Compute output is not ready");
    const auto offset = ((static_cast<std::size_t>(12) * image.extent.x) + 12U) * 4U;
    auto pixel = std::array<std::uint8_t, 4> {};
    std::ranges::copy(std::span {image.rgba}.subspan(offset, pixel.size()), pixel.begin());
    return pixel;
}

template <typename Handle>
void expectSameHandleIdentity(const Handle& left, const Handle& right)
{
    EXPECT_EQ(left, right);
    EXPECT_EQ(std::hash<Handle> {}(left), std::hash<Handle> {}(right));
}

auto verifyComputeProgramHandleIdentity(const panda::Engine& engine) -> bool
{
    const auto computeProgram = createComputeProgram(engine);
    if (!computeProgram.isValid())
    {
        return false;
    }
    auto computeProgramCopy = computeProgram;
    expectSameHandleIdentity(computeProgramCopy, computeProgram);
    auto movedComputeProgram = std::move(computeProgramCopy);
    if (!movedComputeProgram.isValid())
    {
        return false;
    }
    expectSameHandleIdentity(movedComputeProgram, computeProgram);
    movedComputeProgram = panda::compute::ComputeProgram {};
    expectSameHandleIdentity(movedComputeProgram, panda::compute::ComputeProgram {});
    return !movedComputeProgram.isValid();
}

void verifyComputeRendering(const panda::Engine& engine)
{
    const auto computeProgram = createComputeProgram(engine);
    const auto buffer = createBuffer(engine);
    uploadInitialColor(engine, buffer);
    verifyRejectedBatches(engine, computeProgram, buffer);
    verifyInvalidBufferRanges(engine, computeProgram, buffer);
    verifyForeignBuffer(engine, computeProgram);
    verifyUnsupportedComputeDescriptor(engine);
    const auto completion = submitComputeWrite(engine, buffer);
    EXPECT_TRUE(completion.isValid());

    const auto view = createView(engine, buffer);
    const auto pixel = readbackCenter(engine, view);
    EXPECT_GT(pixel[1], 100U);
    EXPECT_LT(pixel[0], 100U);
    EXPECT_LT(pixel[2], 100U);
}
}

TEST(ComputeRenderingSystem, MakesStorageWritesVisibleToCameraShadersAndCpuReadback)
{
    auto engine = panda::Engine::create({.applicationName = "Panda compute rendering system"});
    if (!engine && engine.error().code == panda::ErrorCode::Unsupported)
    {
        GTEST_SKIP() << engine.error().message;
    }
    ASSERT_TRUE(engine) << engine.error().message;
    EXPECT_TRUE(verifyComputeProgramHandleIdentity(*engine));
    verifyComputeRendering(*engine);

    const auto releasedOwners = submitAndReleaseComputeOwners(*engine);
    const auto wait = engine->getSubmissionManager().waitCompletion(releasedOwners, std::chrono::seconds {5});
    ASSERT_TRUE(wait) << wait.error().message;
    EXPECT_EQ(*wait, panda::submission::WaitStatus::Completed);

    std::ignore = submitAndReleaseComputeOwners(*engine);
}
