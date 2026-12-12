#include "Application.hpp"

#include <imgui.h>

#include <cstdlib>
#include <filesystem>
#include <glm/ext/vector_uint2.hpp>
#include <iostream>
#include <panda/Engine.hpp>
#include <panda/diagnostics/Assert.hpp>
#include <panda/rendering/RenderFrame.hpp>
#include <panda/scene/Scene.hpp>
#include <panda/scene/SceneFile.hpp>
#include <panda/tools/Stopwatch.hpp>
#include <panda/tools/gui/Window.hpp>
#include <span>
#include <utility>

#include "ApplicationEditor.hpp"
#include "ApplicationOptions.hpp"
#include "ApplicationScene.hpp"
#include "panda/EngineOptions.hpp"

namespace panda::application
{
namespace
{
class Application final
{
public:
    Application()
        : _window(expect(tools::Window::create({1280, 720}, "Panda - Model viewer"), "Create the window")),
          _engine(expect(Engine::createWithSurface(_window,
                                                   {.applicationName = "Panda model viewer",
                                                    .enableImGui = true,
                                                    .presentationMode = EngineOptions::PresentationMode::Immediate}),
                         "Create the Engine"))
    {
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
            if (const auto saved = scene::saveScene(_scene, *options.save); !saved)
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
        auto stopwatch = tools::Stopwatch {};
        stopwatch.start();
        while (!_window.shouldClose())
        {
            processFrame(stopwatch);
        }
    }

    void processFrame(tools::Stopwatch& stopwatch)
    {
        expect(_window.processInput(), "Poll window input");
        if (expect(_window.isMinimized(), "Check whether the window is minimized"))
        {
            expect(tools::Window::waitForInput(), "Wait while framebuffer is suspended");
            stopwatch.start();
            return;
        }
        const auto extent = expect(_window.getFramebufferExtent(), "Read framebuffer size");
        const auto deltaSeconds = stopwatch.deltaSeconds();
        drawFrame(extent, deltaSeconds);
    }

    void drawFrame(glm::uvec2 extent, float deltaSeconds)
    {
        auto frame = expect(_engine.getWindowRenderer().beginFrame(), "Begin the application frame");
        auto actions = EditorActions {};
        const auto bindingWasActive = _editor.bindingCapture.has_value();
        if (auto* const context = frame.getImGuiContext(); context != nullptr)
        {
            ImGui::SetCurrentContext(context);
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

    void render(RenderFrame& frame, glm::uvec2 extent)
    {
        const auto aspectRatio = static_cast<float>(extent.x) / static_cast<float>(extent.y);
        auto view = expect(_scene.createRenderView(aspectRatio), "Build the application render view");
        expect(appendDebugVisuals(_scene, _engine, view, _editor), "Add application debug visuals");
        const auto rendered = expect(frame.render(view), "Render the application frame");
        if (rendered.status == FrameResult::Status::Suspended)
        {
            expect(tools::Window::waitForInput(), "Wait while presentation is suspended");
        }
    }

    tools::Window _window;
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
