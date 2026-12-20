#include "Application.hpp"

#include <imgui.h>

#include <cstdlib>
#include <filesystem>
#include <glm/ext/vector_uint2.hpp>
#include <iostream>
#include <panda/Engine.hpp>
#include <panda/Stopwatch.hpp>
#include <panda/diagnostics/Assert.hpp>
#include <panda/rendering/FrameResult.hpp>
#include <panda/rendering/RenderFrame.hpp>
#include <panda/scene/Scene.hpp>
#include <panda/scene/io/SceneFile.hpp>
#include <panda/window/Window.hpp>
#include <span>
#include <utility>

#include "ApplicationEditor.hpp"
#include "ApplicationOptions.hpp"
#include "ApplicationScene.hpp"

namespace panda::application
{
namespace
{
class Application final
{
public:
    Application()
        : _window(expect(window::Window::create({1280, 720}, "Panda - Scene Studio"), "Create the window")),
          _engine(expect(
              Engine::createWithSurface(_window, {.applicationName = "Panda - Scene Studio", .enableImGui = true}),
              "Create the Engine"))
    {
        expect(_engine.getFeatures().windowRenderingEnabled, "Window rendering is not enabled");
    }

    Application(const Application&) = delete;
    auto operator=(const Application&) -> Application& = delete;
    Application(Application&&) = delete;
    auto operator=(Application&&) -> Application& = delete;
    ~Application() = default;

    auto run(const ApplicationOptions& options, const std::filesystem::path& assetRoot) -> int
    {
        auto loadedScene = createApplicationScene(_engine, options, assetRoot);
        if (!loadedScene)
        {
            std::cerr << loadedScene.error().message << '\n';
            return EXIT_FAILURE;
        }
        _scene = std::move(*loadedScene);
        if (options.save)
        {
            if (const auto saved = scene::io::saveScene(_scene, *options.save); !saved)
            {
                std::cerr << saved.error().message << '\n';
                return EXIT_FAILURE;
            }
        }
        applyStudioEnvironment(_engine, assetRoot, _scene);
        _editor.appliedSettings = _scene.getSettings();
        _editor.stagedSettings = _editor.appliedSettings;
        runFrames();
        return EXIT_SUCCESS;
    }

private:
    void runFrames()
    {
        auto stopwatch = Stopwatch {};
        stopwatch.start();
        while (!expect(_window.shouldClose(), "Read window close flag"))
        {
            processFrame(stopwatch);
        }
    }

    void processFrame(Stopwatch& stopwatch)
    {
        expect(_window.pollEvents(), "Poll window input");
        const auto extent = expect(_window.getFramebufferExtent(), "Read framebuffer size");
        if (extent.x == 0 || extent.y == 0)
        {
            expect(_window.waitForEvents(), "Wait while framebuffer is suspended");
            stopwatch.start();
            return;
        }
        const auto deltaSeconds = stopwatch.takeDeltaSeconds();
        drawFrame(extent, deltaSeconds);
    }

    void drawFrame(glm::uvec2 extent, float deltaSeconds)
    {
        auto frame = expect(_engine.getWindowRenderer().beginFrame(), "Begin the application frame");
        auto actions = EditorActions {};
        const auto bindingWasActive = _editor.bindingCapture.has_value();
        if (_engine.getFeatures().imguiEnabled)
        {
            ImGui::SetCurrentContext(&frame.getImGuiContext());
            actions = drawApplicationEditor(_scene.getSnapshot(), _editor);
        }
        update(actions, bindingWasActive, deltaSeconds);
        render(frame, extent);
    }

    void update(const EditorActions& actions, bool bindingWasActive, float deltaSeconds)
    {
        if (const auto result = applyEditorActions(_scene, _engine, _editor, actions); !result)
        {
            _editor.error = result.error().message;
        }
        if (!bindingWasActive && !_editor.bindingCapture)
        {
            if (const auto result = updateEditorCamera(_scene, _editor, deltaSeconds); !result)
            {
                _editor.error = result.error().message;
            }
        }
    }

    void render(rendering::RenderFrame& frame, glm::uvec2 extent)
    {
        const auto aspectRatio = static_cast<float>(extent.x) / static_cast<float>(extent.y);
        auto view = expect(_scene.createRenderView(aspectRatio), "Build the application render view");
        expect(appendDebugVisuals(_scene, _engine, view, _editor), "Add application debug visuals");
        const auto rendered = expect(frame.render(view), "Render the application frame");
        const auto presentation = expect(rendered.presentation, "Request application frame presentation");
        if (presentation == rendering::PresentationStatus::Suspended)
        {
            expect(_window.waitForEvents(), "Wait while presentation is suspended");
        }
    }

    window::Window _window;
    Engine _engine;
    scene::Scene _scene;
    EditorState _editor;
};
}

auto run(std::span<char*> arguments) -> int
{
    const auto options = parseApplicationOptions(arguments);
    if (!options)
    {
        std::cerr << options.error().message << '\n';
        return EXIT_FAILURE;
    }
    const auto assetRoot = std::filesystem::path {PANDA_EXAMPLE_ASSET_ROOT};
    auto application = Application {};
    return application.run(*options, assetRoot);
}
}
