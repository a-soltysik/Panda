#include <cstddef>
#include <cstdlib>
#include <exception>
#include <expected>
#include <glm/ext/vector_uint2.hpp>
#include <iostream>
#include <memory>
#include <panda/Engine.hpp>
#include <panda/EngineOptions.hpp>
#include <panda/base/Error.hpp>
#include <panda/diagnostics/Assert.hpp>
#include <panda/rendering/FrameResult.hpp>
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
         demo::compute::ComputeBackend& backend,
         glm::uvec2 initialExtent)
{
    const auto particles = backend.getBuffer();
    demo::compute::uploadInitialParticles(engine, particles);
    const auto drawProgram = demo::compute::createParticleProgram(engine);
    auto view = demo::compute::createView(drawProgram, particles, initialExtent);
    const auto& renderer = engine.getWindowRenderer();

    panda::expect(window.runLoop([&](panda::tools::Window::FrameInfo frame) {
        demo::compute::updateView(view, particles, frame.framebufferExtent);
        backend.update(frame.deltaSeconds);
        return renderer.beginFrame().and_then([&](auto&& scope) {
            return scope.render(view).and_then(continueAfterPresentation);
        });
    }),
                  "Run compute particle fountain");
}

void runExample(demo::compute::BackendKind kind)
{
    constexpr auto initialExtent = glm::uvec2 {1280, 720};
    const auto* const title = kind == demo::compute::BackendKind::Vulkan ? "Panda - Vulkan particle fountain"
                                                                         : "Panda - CUDA particle fountain";
    const auto window = panda::expect(panda::tools::Window::create(initialExtent, title), "Create window");
    auto engine = panda::expect(panda::Engine::createWithSurface(
                                    window,
                                    {.applicationName = "Panda particle fountain",
                                     .externalMemorySupport = panda::EngineOptions::ExternalMemorySupport::Optional}),
                                "Create Engine");
    if (kind == demo::compute::BackendKind::Cuda)
    {
        run(window, engine, *demo::compute::createCudaBackend(engine), initialExtent);
    }
    else
    {
        run(window, engine, *demo::compute::createVulkanBackend(engine), initialExtent);
    }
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
        runExample(kind);
        return EXIT_SUCCESS;
    }
    catch (const std::exception& error)
    {
        panda::panic(error.what());
    }
}
