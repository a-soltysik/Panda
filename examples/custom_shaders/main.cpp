#include <array>
#include <cstddef>
#include <cstdlib>
#include <demo/shader/ShaderResources.hpp>
#include <exception>
#include <expected>
#include <glm/ext/vector_uint2.hpp>
#include <glm/trigonometric.hpp>
#include <iostream>
#include <memory>
#include <panda/Engine.hpp>
#include <panda/Error.hpp>
#include <panda/diagnostics/Assert.hpp>
#include <panda/diagnostics/log/Logger.hpp>
#include <panda/geometry/Cube.hpp>
#include <panda/rendering/Camera.hpp>
#include <panda/rendering/FrameResult.hpp>
#include <panda/rendering/GraphicsProgram.hpp>
#include <panda/rendering/RenderView.hpp>
#include <panda/rendering/ShaderResources.hpp>
#include <panda/resources/Mesh.hpp>
#include <panda/submission/UploadBatch.hpp>
#include <panda/window/Window.hpp>
#include <ranges>
#include <span>
#include <tuple>
#include <vector>

namespace
{
struct alignas(16) GyroidParameters
{
    float elapsedSeconds {};
    std::array<float, 3> padding {};
};

static_assert(sizeof(GyroidParameters) == 16);

auto createCube(const panda::Engine& engine) -> panda::resources::Mesh
{
    const auto geometry = panda::geometry::createCubeGeometry();
    const auto cube = panda::expect(engine.getResourceManager().createMeshForGeometry(geometry), "Create cube mesh");
    auto upload = engine.getSubmissionManager().createUploadBatch();
    panda::expect(upload.write(cube, geometry), "Upload cube geometry");
    std::ignore = panda::expect(upload.submit(), "Submit cube upload");
    return cube;
}

auto createGyroidProgram(const panda::Engine& engine) -> panda::rendering::GraphicsProgram
{
    const auto vertex = panda::expect(demo::shader::findShader("gyroid.vert"), "Find gyroid vertex shader");
    const auto fragment = panda::expect(demo::shader::findShader("gyroid.frag"), "Find gyroid fragment shader");
    return panda::expect(engine.getResourceManager().createGraphicsProgram({
                             .vertex = {.words = vertex.words,   .label = vertex.key  },
                             .fragment = {.words = fragment.words, .label = fragment.key},
                             .vertexInput = panda::rendering::ShaderVertexInput::StandardMesh,
                             .shadow = panda::rendering::ShaderShadowMode::None
    }),
                         "Create gyroid shader program");
}

auto createResources(float elapsedSeconds) -> panda::rendering::ShaderResources
{
    const auto parameters = GyroidParameters {.elapsedSeconds = elapsedSeconds};
    const auto bytes = std::as_bytes(std::span {&parameters, std::size_t {1}});
    return panda::rendering::ShaderResources {std::vector {panda::rendering::ShaderResourceBinding {
        .name = "params",
        .resource = panda::rendering::ShaderUniformBlock {.bytes = std::vector(std::from_range, bytes)}}}};
}

auto createCamera(glm::uvec2 extent) -> panda::rendering::RenderCamera
{
    return panda::expect(
        panda::rendering::createRenderCamera({
            .position = {2.1F, 1.5F, 4.2F},
            .target = {},
            .up = {0.0F, 1.0F, 0.0F},
            .aspectRatio = static_cast<float>(extent.x) / static_cast<float>(extent.y),
            .lens = panda::rendering::PerspectiveLens {.verticalFieldOfViewRadians = glm::radians(44.0F),
                         .nearPlane = 0.1F,
                         .farPlane = 20.0F}
    }),
        "Create camera");
}

auto createView(const panda::resources::Mesh& cube, const panda::rendering::GraphicsProgram& program, glm::uvec2 extent)
    -> panda::rendering::RenderView
{
    auto material = panda::rendering::Material {};
    material.shaderProgram = program;
    return {.camera = createCamera(extent),
            .meshes = {{.mesh = cube, .material = material, .shaderResources = createResources(0.0F)}}};
}

auto continueAfterPresentation(const panda::rendering::FrameResult& frame)
    -> panda::Result<panda::window::Window::LoopAction>
{
    if (!frame.presentation)
    {
        return std::unexpected {frame.presentation.error()};
    }
    return panda::window::Window::LoopAction::Continue;
}

void run(const panda::window::Window& window,
         const panda::Engine& engine,
         const panda::resources::Mesh& cube,
         const panda::rendering::GraphicsProgram& program,
         glm::uvec2 initialExtent)
{
    auto elapsedSeconds = 0.0F;
    auto view = createView(cube, program, initialExtent);
    panda::expect(window.runLoop([&](panda::window::Window::FrameInfo frame) {
        elapsedSeconds += frame.deltaSeconds;
        view.camera = createCamera(frame.framebufferExtent);
        view.meshes.front().shaderResources = createResources(elapsedSeconds);
        return engine.getWindowRenderer().beginFrame().and_then([&](auto&& scope) {
            return scope.render(view).and_then(continueAfterPresentation);
        });
    }),
                  "Run animated gyroid");
}
}

auto main() -> int
{
    try
    {
        std::ignore = panda::log::Logger::instance().addSink(std::make_unique<panda::log::StreamSink>(std::clog));
        constexpr auto initialExtent = glm::uvec2 {1280, 720};
        const auto window =
            panda::expect(panda::window::Window::create(initialExtent, "Panda - Custom shaders"), "Create window");
        const auto engine =
            panda::expect(panda::Engine::createWithSurface(window, {.applicationName = "Panda custom shaders"}),
                          "Create Engine");
        panda::expect(engine.getFeatures().windowRenderingEnabled, "Window rendering is not enabled");
        const auto cube = createCube(engine);
        const auto program = createGyroidProgram(engine);
        run(window, engine, cube, program, initialExtent);
        return EXIT_SUCCESS;
    }
    catch (const std::exception& error)
    {
        panda::panic(error.what());
    }
}
