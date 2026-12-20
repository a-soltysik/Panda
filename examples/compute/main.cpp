#include <cstddef>
#include <cstdlib>
#include <exception>
#include <expected>
#include <glm/ext/vector_uint2.hpp>
#include <iostream>
#include <memory>
#include <panda/Engine.hpp>
#include <panda/EngineOptions.hpp>
#include <panda/Error.hpp>
#include <panda/diagnostics/Assert.hpp>
#include <panda/rendering/FrameResult.hpp>
#include <panda/window/Window.hpp>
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
    const auto backend = std::string_view {arguments.size() == 1 ? "vulkan" : arguments[2]};
    if (backend == "vulkan")
    {
        return demo::compute::BackendKind::Vulkan;
    }
    if (backend == "cuda")
    {
        return demo::compute::BackendKind::Cuda;
    }
    panda::panic("Compute backend must be 'vulkan' or 'cuda'");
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
         demo::compute::ComputeBackend& backend,
         glm::uvec2 initialExtent)
{
    const auto particles = backend.getBuffer();
    demo::compute::uploadInitialParticles(engine, particles);
    const auto drawProgram = demo::compute::createParticleProgram(engine);
    auto view = demo::compute::createView(drawProgram, particles, initialExtent);
    const auto& renderer = engine.getWindowRenderer();

    panda::expect(window.runLoop([&](panda::window::Window::FrameInfo frame) {
        demo::compute::updateView(view, particles, frame.framebufferExtent);
        backend.update(frame.deltaSeconds);
        return renderer.beginFrame().and_then([&](auto&& scope) {
            return scope.render(view).and_then(continueAfterPresentation);
        });
    }),
                  "Run compute particle fountain");
}

auto runExample(demo::compute::BackendKind kind) -> int
{
    constexpr auto initialExtent = glm::uvec2 {1280, 720};
    const auto* const title = kind == demo::compute::BackendKind::Vulkan ? "Panda - Vulkan particle fountain"
                                                                         : "Panda - CUDA particle fountain";
    const auto window = panda::expect(panda::window::Window::create(initialExtent, title), "Create window");
    auto engine = panda::expect(panda::Engine::createWithSurface(
                                    window,
                                    {.applicationName = "Panda particle fountain",
                                     .externalMemorySupport = panda::EngineOptions::ExternalMemorySupport::Optional}),
                                "Create Engine");
    const auto features = engine.getFeatures();
    panda::expect(features.windowRenderingEnabled, "Window rendering is not enabled");
    if (kind == demo::compute::BackendKind::Cuda)
    {
        if (!features.externalMemoryExportEnabled)
        {
            std::cerr << "The selected Vulkan device does not support external memory export.\n";
            return EXIT_FAILURE;
        }
        if (!features.externalSemaphoreExportEnabled)
        {
            std::cerr << "The selected Vulkan device does not support external timeline semaphore export.\n";
            return EXIT_FAILURE;
        }
        run(window, engine, *demo::compute::createCudaBackend(engine), initialExtent);
    }
    else
    {
        run(window, engine, *demo::compute::createVulkanBackend(engine), initialExtent);
    }
    return EXIT_SUCCESS;
}
}

auto main(int argc, char** argv) -> int
{
    try
    {
        const auto kind = parseArguments(argc, argv);
        if (kind == demo::compute::BackendKind::Cuda && !demo::compute::cudaBackendAvailable())
        {
            std::cerr << "The CUDA backend is not included in this build.\n";
            return EXIT_FAILURE;
        }
        return runExample(kind);
    }
    catch (const std::exception& error)
    {
        panda::panic(error.what());
    }
}
