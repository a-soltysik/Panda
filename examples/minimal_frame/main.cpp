#include <cstdlib>
#include <exception>
#include <expected>
#include <functional>
#include <panda/Engine.hpp>
#include <panda/Error.hpp>
#include <panda/diagnostics/Assert.hpp>
#include <panda/rendering/FrameResult.hpp>
#include <panda/rendering/RenderView.hpp>
#include <panda/window/Window.hpp>

namespace
{
auto renderSingleFrame(const panda::Engine& engine,
                       const panda::rendering::RenderView& view,
                       [[maybe_unused]] panda::window::Window::FrameInfo frameInfo)
    -> panda::Result<panda::window::Window::LoopAction>
{
    auto scope = engine.getWindowRenderer().beginFrame();
    if (!scope)
    {
        return std::unexpected {scope.error()};
    }
    const auto frame = scope->render(view);
    if (!frame)
    {
        return std::unexpected {frame.error()};
    }
    if (!frame->presentation)
    {
        return std::unexpected {frame->presentation.error()};
    }
    if (*frame->presentation == panda::rendering::PresentationStatus::Suspended)
    {
        return panda::window::Window::LoopAction::WaitForEvents;
    }
    return panda::window::Window::LoopAction::Continue;
}
}

auto main() -> int
{
    try
    {
        const auto window =
            panda::expect(panda::window::Window::create({640, 480}, "Panda - Minimal frame"), "Create window");
        const auto engine = panda::expect(panda::Engine::createWithSurface(window), "Create Engine");
        panda::expect(engine.getFeatures().windowRenderingEnabled, "Window rendering is not enabled");
        const auto view = panda::rendering::RenderView {
            .backgroundColor = {0.05F, 0.08F, 0.14F}
        };
        const auto renderFrame = std::bind_front(renderSingleFrame, std::cref(engine), std::cref(view));

        panda::expect(window.runLoop(renderFrame), "Run minimal frame");
        return EXIT_SUCCESS;
    }
    catch (const std::exception& error)
    {
        panda::panic(error.what());
    }
}
