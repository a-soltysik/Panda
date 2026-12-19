#include <array>
#include <cstddef>
#include <cstdlib>
#include <exception>
#include <expected>
#include <glm/ext/vector_uint2.hpp>
#include <glm/trigonometric.hpp>
#include <iostream>
#include <memory>
#include <panda/Engine.hpp>
#include <panda/base/Error.hpp>
#include <panda/diagnostics/Assert.hpp>
#include <panda/diagnostics/Logger.hpp>
#include <panda/geometry/Cube.hpp>
#include <panda/rendering/Camera.hpp>
#include <panda/rendering/FrameResult.hpp>
#include <panda/rendering/RenderView.hpp>
#include <panda/resources/Mesh.hpp>
#include <panda/resources/PixelFormat.hpp>
#include <panda/resources/Texture.hpp>
#include <panda/submission/UploadBatch.hpp>
#include <panda/tools/gui/Window.hpp>
#include <span>
#include <tuple>

namespace
{
struct SceneResources
{
    panda::Mesh cube;
    panda::Texture texture;
};

auto createSceneResources(const panda::Engine& engine) -> SceneResources
{
    static constexpr auto pixels = std::array {
        std::array {std::byte {0xf2}, std::byte {0x67}, std::byte {0x35}, std::byte {0xff}},
        std::array {std::byte {0x37}, std::byte {0xa8}, std::byte {0xd4}, std::byte {0xff}},
        std::array {std::byte {0xf5}, std::byte {0xc9}, std::byte {0x56}, std::byte {0xff}},
        std::array {std::byte {0x42}, std::byte {0x54}, std::byte {0x91}, std::byte {0xff}},
    };
    const auto geometry = panda::createCubeGeometry();
    auto resources = SceneResources {
        .cube = panda::expect(engine.getResourceManager().createMeshForGeometry(geometry), "Create cube mesh"),
        .texture =
            panda::expect(engine.getResourceManager().createTexture(
                              {.extent = {2, 2},
                                                                                  .format = panda::PixelFormat::Rgba8Srgb,
                                                                                  .usage = panda::TextureUsage::TransferDestination | panda::TextureUsage::Sampled}
                              ),
                          "Create cube texture"),
    };
    auto upload = engine.getSubmissionManager().createUploadBatch();
    panda::expect(upload.write(resources.cube, geometry), "Upload cube geometry");
    panda::expect(upload.write(resources.texture, std::as_bytes(std::span {pixels})), "Upload cube texture");
    std::ignore = panda::expect(upload.submit(), "Submit scene upload");
    return resources;
}

auto createCamera(glm::uvec2 extent) -> panda::RenderCamera
{
    return panda::expect(panda::createRenderCamera({
                             .position = {3.0F, 2.4F, 4.0F},
                             .target = {},
                             .up = {0.0F, 1.0F, 0.0F},
                             .aspectRatio = static_cast<float>(extent.x) / static_cast<float>(extent.y),
                             .lens = panda::PerspectiveLens {.verticalFieldOfViewRadians = glm::radians(48.0F),
                                          .nearPlane = 0.1F,
                                          .farPlane = 20.0F}
    }),
                         "Create camera");
}

auto createView(const SceneResources& resources, glm::uvec2 extent) -> panda::RenderView
{
    auto material = panda::Material {};
    material.baseColorTexture = resources.texture;
    return {.camera = createCamera(extent),
            .lights = {panda::DirectionalLight {.direction = {-0.5F, -0.8F, -0.6F}, .settings = {.shadow = {}}}},
            .meshes = {{.mesh = resources.cube, .material = material, .shaderResources = {}}},
            .environment = {},
            .skybox = {},
            .proceduralDraws = {}};
}

auto continueAfterPresentation(const panda::FrameResult& frame) -> panda::Result<panda::tools::Window::LoopAction>
{
    if (!frame.presentation)
    {
        return std::unexpected {frame.presentation.error()};
    }
    return panda::tools::Window::LoopAction::Continue;
}

void run(const panda::tools::Window& window,
         const panda::Engine& engine,
         const SceneResources& resources,
         glm::uvec2 initialExtent)
{
    auto view = createView(resources, initialExtent);
    panda::expect(window.runLoop([&](panda::tools::Window::FrameInfo frame) {
        view.camera = createCamera(frame.framebufferExtent);
        return engine.getWindowRenderer().beginFrame().and_then([&](auto&& scope) {
            return scope.render(view).and_then(continueAfterPresentation);
        });
    }),
                  "Run simple scene");
}
}

auto main() -> int
{
    try
    {
        std::ignore = panda::log::Logger::instance().addSink(std::make_unique<panda::log::StreamSink>(std::clog));
        static constexpr auto initialExtent = glm::uvec2 {1280, 720};
        const auto window =
            panda::expect(panda::tools::Window::create(initialExtent, "Panda - First frame"), "Create window");
        const auto engine =
            panda::expect(panda::Engine::createWithSurface(window, {.applicationName = "Panda first frame"}),
                          "Create Engine");
        const auto resources = createSceneResources(engine);
        run(window, engine, resources, initialExtent);
        return EXIT_SUCCESS;
    }
    catch (const std::exception& error)
    {
        panda::panic(error.what());
    }
}
