#include "Application.hpp"

#include <cstddef>
#include <cstdlib>
#include <expected>
#include <filesystem>
#include <optional>
#include <panda/Engine.hpp>
#include <panda/base/Error.hpp>
#include <panda/diagnostics/Assert.hpp>
#include <panda/rendering/RenderView.hpp>
#include <panda/scene/Scene.hpp>
#include <panda/tools/gui/Window.hpp>
#include <span>
#include <string_view>
#include <utility>

#include "AssetSources.hpp"
#include "ScenePersistence.hpp"

namespace panda::application
{
namespace
{
struct Options
{
    std::optional<std::filesystem::path> load;
    std::optional<std::filesystem::path> save;
};

auto parseOptions(std::span<char*> arguments) -> Result<Options>
{
    auto options = Options {};
    for (auto index = std::size_t {1}; index < arguments.size(); ++index)
    {
        const auto argument = std::string_view {arguments[index]};
        if ((argument != "--load" && argument != "--save") || index + 1 >= arguments.size())
        {
            return std::unexpected {
                makeError(ErrorCode::InvalidArgument, "Usage: app [--load scene.json] [--save scene.json]")};
        }
        const auto path = std::filesystem::path {arguments[++index]};
        if (argument == "--load")
        {
            options.load = path;
        }
        else
        {
            options.save = path;
        }
    }
    return options;
}

auto addCamera(scene::Scene& scene) -> Result<void>
{
    const auto camera = scene.createEntity({.name = "Camera", .transform = {.position = {0.0F, 0.0F, 3.0F}}});
    if (!camera)
    {
        return std::unexpected {camera.error()};
    }
    if (auto result = scene.setCamera(*camera, scene::PerspectiveCamera {}); !result)
    {
        return result;
    }
    return scene.setActiveCamera(*camera);
}

auto addCube(scene::Scene& scene, const Engine& engine) -> Result<void>
{
    const auto cube = scene.createEntity({.name = "Cube"});
    if (!cube)
    {
        return std::unexpected {cube.error()};
    }
    if (auto result = scene.setMesh(*cube, scene::MeshInstance {.mesh = uploadCube(engine)}); !result)
    {
        return result;
    }
    auto material = Material {};
    material.baseColor = {0.35F, 0.55F, 0.85F, 1.0F};
    const auto materialId = scene.registerMaterial(std::move(material));
    if (!materialId)
    {
        return std::unexpected {materialId.error()};
    }
    return scene.setSceneMaterial(*cube, *materialId);
}

auto createScene(const Engine& engine) -> Result<scene::Scene>
{
    auto scene = scene::Scene {};
    if (auto camera = addCamera(scene); !camera)
    {
        return std::unexpected {camera.error()};
    }
    if (auto cube = addCube(scene, engine); !cube)
    {
        return std::unexpected {cube.error()};
    }
    return scene;
}

auto loadScene(const std::filesystem::path& path, const Engine& engine) -> Result<scene::Scene>
{
    auto document = readApplicationDocument(path);
    if (!document)
    {
        return std::unexpected {document.error()};
    }
    auto assets = loadAssets(engine, document->assets);
    if (!assets)
    {
        return std::unexpected {assets.error()};
    }
    return scene::Scene::fromDocument(document->scene, *assets);
}

void renderLoop(const tools::Window& window, const Engine& engine, scene::Scene& scene)
{
    const auto& renderer = engine.getWindowRenderer();
    while (!window.shouldClose())
    {
        const auto extent = expect(window.getFramebufferExtent(), "Read framebuffer size");
        if (extent.x == 0 || extent.y == 0)
        {
            expect(tools::Window::waitForInput(), "Wait while framebuffer is suspended");
            continue;
        }
        const auto aspectRatio = static_cast<float>(extent.x) / static_cast<float>(extent.y);
        const auto view = expect(scene.createRenderView(aspectRatio), "Build the scene render view");
        const auto frame = expect(renderer.render(view), "Render the scene");
        expect(frame.status == FrameResult::Status::Suspended ? tools::Window::waitForInput() : window.processInput(),
               "Process window input");
    }
}
}

auto run(std::span<char*> arguments) -> int
{
    const auto options = expect(parseOptions(arguments), "Parse application arguments");
    const auto window = expect(tools::Window::create({1280, 720}, "Panda application"), "Create the window");
    const auto engine =
        expect(Engine::createWithSurface(window, {.applicationName = "Panda application"}), "Create the Engine");
    auto scene = options.load ? expect(loadScene(*options.load, engine), "Load the scene")
                              : expect(createScene(engine), "Create the scene");
    if (options.save)
    {
        expect(writeSceneDocument(*options.save, scene), "Save the scene document");
    }
    renderLoop(window, engine, scene);
    return EXIT_SUCCESS;
}
}
