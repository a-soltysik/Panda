#include "ComputeScene.hpp"

#include <array>
#include <cstddef>
#include <demo/compute/ShaderResources.hpp>
#include <glm/ext/vector_uint2.hpp>
#include <glm/trigonometric.hpp>
#include <panda/Engine.hpp>
#include <panda/diagnostics/Assert.hpp>
#include <panda/rendering/Camera.hpp>
#include <panda/rendering/GraphicsProgram.hpp>
#include <panda/rendering/RenderView.hpp>
#include <panda/rendering/ShaderResources.hpp>
#include <panda/resources/Buffer.hpp>
#include <panda/resources/BufferRange.hpp>
#include <panda/submission/UploadBatch.hpp>
#include <ranges>
#include <span>
#include <tuple>
#include <vector>

#include "ParticleData.hpp"

namespace demo::compute
{
auto createParticleProgram(const panda::Engine& engine) -> panda::GraphicsProgram
{
    const auto vertex = panda::expect(demo::compute::findShader("particles.vert"), "Find particle vertex shader");
    const auto fragment = panda::expect(demo::compute::findShader("particles.frag"), "Find particle fragment shader");
    return panda::expect(engine.getResourceManager().createGraphicsProgram({
                             .vertex = {.words = vertex.words,   .label = vertex.key  },
                             .fragment = {.words = fragment.words, .label = fragment.key},
                             .vertexInput = panda::ShaderVertexInput::Procedural,
                             .shadow = panda::ShaderShadowMode::None
    }),
                         "Create particle program");
}

namespace
{
struct alignas(4U * sizeof(float)) ParticleDrawParameters
{
    float aspectRatio {};
    std::array<float, 3> padding {};
};

static_assert(sizeof(ParticleDrawParameters) == 4U * sizeof(float));

auto createCamera(glm::uvec2 extent) -> panda::RenderCamera
{
    return panda::expect(panda::createRenderCamera({
                             .position = {1.2F,                                              1.4F, 2.0F},
                             .target = {0.0F,                                              0.8F, 0.0F},
                             .up = {0.0F,                                              1.0F, 0.0F},
                             .aspectRatio = static_cast<float>(extent.x) / static_cast<float>(extent.y),
                             .lens = panda::PerspectiveLens {.verticalFieldOfViewRadians = glm::radians(55.0F),
                                          .nearPlane = 0.1F,
                                          .farPlane = 30.0F                                            }
    }),
                         "Create camera");
}

auto createResources(const panda::Buffer& buffer, glm::uvec2 extent) -> panda::ShaderResources
{
    const auto parameters =
        ParticleDrawParameters {.aspectRatio = static_cast<float>(extent.x) / static_cast<float>(extent.y)};
    const auto bytes = std::as_bytes(std::span {&parameters, std::size_t {1}});
    return panda::ShaderResources {
        std::vector {panda::ShaderResourceBinding {
                         .name = "particleBuffer",
                         .resource = panda::BufferRange {.buffer = buffer, .sizeBytes = buffer.getSizeBytes()}},
                     panda::ShaderResourceBinding {
                         .name = "drawParameters",
                         .resource = panda::ShaderUniformBlock {.bytes = std::vector(std::from_range, bytes)}}}
    };
}
}

void uploadInitialParticles(const panda::Engine& engine, const panda::Buffer& buffer)
{
    const auto particles = createInitialParticles();
    auto upload = engine.getSubmissionManager().createUploadBatch();
    panda::expect(upload.write(buffer, 0, std::as_bytes(std::span {particles})), "Upload particle state");
    std::ignore = panda::expect(upload.submit(), "Submit particle upload");
}

auto createView(const panda::GraphicsProgram& program, const panda::Buffer& buffer, glm::uvec2 extent)
    -> panda::RenderView
{
    return {.camera = createCamera(extent),
            .lights = {},
            .meshes = {},
            .environment = {},
            .skybox = {},
            .proceduralDraws = {{.shaderProgram = program,
                                 .shaderResources = createResources(buffer, extent),
                                 .vertexCount = 6,
                                 .instanceCount = particleCount}}};
}

void updateView(panda::RenderView& view, const panda::Buffer& buffer, glm::uvec2 extent)
{
    view.camera = createCamera(extent);
    view.proceduralDraws.front().shaderResources = createResources(buffer, extent);
}
}
