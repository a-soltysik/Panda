#include <cstddef>
#include <exception>
#include <glm/ext/vector_uint2.hpp>
#include <panda/Engine.hpp>
#include <panda/EngineOptions.hpp>
#include <panda/diagnostics/Assert.hpp>
#include <panda/rendering/FrameResult.hpp>
#include <panda/tools/Stopwatch.hpp>
#include <panda/tools/gui/Window.hpp>
#include <span>
#include <string_view>

#include "ComputeBackend.hpp"
#include "ComputeScene.hpp"

namespace
{
auto parseArguments(int argc, char** argv) -> demo::compute::BackendKind
{
    const auto arguments = std::span {argv, static_cast<std::size_t>(argc)};
    panda::expect(arguments.size() == 1 || (arguments.size() == 3 && std::string_view {arguments[1]} == "--backend"),
                  "Usage: compute_backend_demo [--backend vulkan|cuda]");
    return demo::compute::parseBackendKind(arguments.size() == 1 ? "vulkan" : arguments[2]);
}

void run(const panda::tools::Window& window,
         const panda::Engine& engine,
         const demo::compute::Scene& scene,
         demo::compute::ComputeBackend& backend)
{
    const auto& renderer = engine.getWindowRenderer();
    auto extent = glm::uvec2 {1280, 720};
    auto view = demo::compute::createView(scene, backend.getBuffer(), extent);
    auto stopwatch = panda::tools::Stopwatch {};
    stopwatch.start();
    while (!window.shouldClose())
    {
        if (panda::expect(window.isMinimized(), "Check whether the window is minimized"))
        {
            panda::expect(panda::tools::Window::waitForInput(), "Wait while window is suspended");
            stopwatch.start();
            continue;
        }
        extent = panda::expect(window.getFramebufferExtent(), "Read framebuffer size");
        demo::compute::updateCamera(view, extent);
        backend.update(stopwatch.deltaSeconds());
        const auto frame = panda::expect(renderer.beginFrame().and_then([&](auto&& scope) {
            return scope.render(view);
        }),
                                         "Render compute-updated confetti");
        panda::expect(frame.status == panda::FrameResult::Status::Suspended ? panda::tools::Window::waitForInput()
                                                                            : window.processInput(),
                      "Process window input");
    }
}

void runExample(demo::compute::BackendKind kind)
{
    const auto* const title =
        kind == demo::compute::BackendKind::Vulkan ? "Panda - Vulkan confetti" : "Panda - CUDA confetti";
    const auto window = panda::expect(panda::tools::Window::create({1280, 720}, title), "Create window");
    auto engine = panda::expect(panda::Engine::createWithSurface(
                                    window,
                                    {.applicationName = "Panda compute confetti",
                                     .externalBufferSupport = panda::EngineOptions::ExternalBufferSupport::Optional}),
                                "Create Engine");
    const auto backend = demo::compute::createBackend(engine, kind);
    demo::compute::uploadInitialParticles(engine, backend->getBuffer());
    const auto scene = demo::compute::createScene(engine);
    run(window, engine, scene, *backend);
}
}

auto main(int argc, char** argv) -> int
{
    try
    {
        runExample(parseArguments(argc, argv));
        return 0;
    }
    catch (const std::exception& error)
    {
        panda::panic(error.what());
    }
}
