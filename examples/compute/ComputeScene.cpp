#include "ComputeScene.hpp"

#include <demo/compute_scene/ShaderResources.hpp>
#include <glm/ext/vector_uint2.hpp>
#include <glm/trigonometric.hpp>
#include <panda/Engine.hpp>
#include <panda/diagnostics/Assert.hpp>
#include <panda/rendering/Camera.hpp>
#include <panda/rendering/RenderView.hpp>
#include <panda/rendering/ShaderProgram.hpp>
#include <panda/rendering/ShaderResources.hpp>
#include <panda/resources/Buffer.hpp>
#include <panda/submission/UploadBatch.hpp>
#include <span>
#include <tuple>
#include <utility>
#include <vector>

#include "ParticleData.hpp"

namespace demo::compute
{
namespace
{
auto createProgram(const panda::Engine& engine) -> panda::ShaderProgram
{
    const auto vertex = panda::expect(demo::compute_scene::findShader("particles.vert"), "Find particle vertex shader");
    const auto fragment =
        panda::expect(demo::compute_scene::findShader("particles.frag"), "Find particle fragment shader");
    return panda::expect(
        engine.getResourceManager().createShaderProgram({
            .vertex = {.words = vertex.words,   .stage = panda::ShaderStage::Vertex,   .label = vertex.key  },
            .fragment = {.words = fragment.words, .stage = panda::ShaderStage::Fragment, .label = fragment.key},
            .vertexInput = panda::ShaderVertexInput::Procedural,
            .shadow = panda::ShaderShadowMode::None
    }),
        "Create particle program");
}

auto createCamera(glm::uvec2 extent) -> panda::RenderCamera
{
    return panda::expect(panda::createPerspectiveCamera({
                             .position = {3.8F, 3.2F, 6.5F},
                             .target = {0.0F, 1.2F, 0.0F},
                             .up = {0.0F, 1.0F, 0.0F},
                             .verticalFieldOfViewRadians = glm::radians(55.0F),
                             .aspectRatio = static_cast<float>(extent.x) / static_cast<float>(extent.y),
                             .nearPlane = 0.1F,
                             .farPlane = 30.0F
    }),
                         "Create camera");
}
}

auto createScene(const panda::Engine& engine) -> Scene
{
    return {.program = createProgram(engine)};
}

void uploadInitialParticles(const panda::Engine& engine, const panda::Buffer& buffer)
{
    const auto particles = createInitialParticles();
    auto upload = panda::expect(engine.getSubmissionManager().createUploadBatch(), "Create particle upload");
    panda::expect(upload.write(buffer, 0, std::as_bytes(std::span {particles})), "Upload particle state");
    std::ignore = panda::expect(upload.submit(), "Submit particle upload");
}

auto createView(const Scene& scene, const panda::Buffer& buffer, glm::uvec2 extent) -> panda::RenderView
{
    auto resources = panda::ShaderResources {std::vector {panda::ShaderResourceBinding {
        .name = "particleBuffer",
        .resource = panda::ShaderBufferRange {.buffer = buffer, .size = buffer.getSize()}}}};
    return {.camera = createCamera(extent),
            .lights = {},
            .meshes = {},
            .environment = {},
            .skybox = {},
            .proceduralDraws = {{.shaderProgram = scene.program,
                                 .shaderResources = std::move(resources),
                                 .vertexCount = 6,
                                 .instanceCount = particleCount}}};
}

void updateCamera(panda::RenderView& view, glm::uvec2 extent)
{
    view.camera = createCamera(extent);
}
}
