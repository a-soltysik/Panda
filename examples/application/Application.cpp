#include "Application.hpp"

#include <cstdlib>
#include <expected>
#include <filesystem>
#include <format>
#include <glm/ext/quaternion_float.hpp>
#include <glm/ext/vector_float3.hpp>
#include <glm/geometric.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/trigonometric.hpp>
#include <optional>
#include <panda/Engine.hpp>
#include <panda/base/Error.hpp>
#include <panda/diagnostics/Assert.hpp>
#include <panda/diagnostics/Logger.hpp>
#include <panda/import/Importer.hpp>
#include <panda/math/Transform.hpp>
#include <panda/rendering/RenderView.hpp>
#include <panda/scene/Scene.hpp>
#include <panda/scene/SceneFile.hpp>
#include <panda/tools/gui/Window.hpp>
#include <ranges>
#include <span>
#include <string_view>
#include <utility>

namespace panda::application
{
namespace
{
constexpr auto tableTopHeight = 0.7994F;

struct Options
{
    std::optional<std::filesystem::path> load;
    std::optional<std::filesystem::path> save;
    std::optional<std::filesystem::path> model;
};

auto setOption(Options& options, std::string_view argument, std::filesystem::path path) -> Result<void>
{
    if (argument == "--load")
    {
        options.load = std::move(path);
    }
    else if (argument == "--save")
    {
        options.save = std::move(path);
    }
    else if (argument == "--import")
    {
        options.model = std::move(path);
    }
    else
    {
        return std::unexpected {makeError(ErrorCode::InvalidArgument, "Unknown application option")};
    }
    return {};
}

auto parseOptions(std::span<char*> arguments) -> Result<Options>
{
    auto options = Options {};
    auto remaining = arguments.subspan(1);
    while (!remaining.empty())
    {
        const auto argument = std::string_view {remaining.front()};
        remaining = remaining.subspan(1);
        if (remaining.empty())
        {
            return std::unexpected {makeError(ErrorCode::InvalidArgument, "Every option requires a path")};
        }
        auto path = std::filesystem::path {remaining.front()};
        remaining = remaining.subspan(1);
        if (auto result = setOption(options, argument, std::move(path)); !result)
        {
            return std::unexpected {std::move(result.error())};
        }
    }
    if (options.load && options.model)
    {
        return std::unexpected {makeError(ErrorCode::InvalidArgument, "--import cannot be combined with --load")};
    }
    return options;
}

void reportImportWarnings(const panda::import::ImportedAsset& asset)
{
    if (asset.warnings.empty())
    {
        return;
    }
    const auto warnings = asset.warnings | std::views::transform([](const panda::import::ImportWarning& warning) {
                              return warning.selector.empty()
                                         ? warning.message
                                         : std::format("{}: {}", warning.selector, warning.message);
                          });
    panda::log::warning("Import warnings: {}", warnings);
}

void addModel(panda::scene::Scene& scene, const panda::import::ImportedAsset& asset, const panda::Transform& transform)
{
    reportImportWarnings(asset);
    const auto root = panda::expect(asset.instantiate(scene), "Add imported scene model").root;
    panda::expect(scene.setLocalTransform(root, transform), "Place imported scene model");
}

auto rotationToward(glm::vec3 position, glm::vec3 target) -> glm::quat
{
    return glm::quatLookAtRH(glm::normalize(target - position), glm::vec3 {0.0F, 1.0F, 0.0F});
}

void addCamera(panda::scene::Scene& scene)
{
    static constexpr auto position = glm::vec3 {0.68F, 1.52F, 0.9F};
    const auto camera = panda::expect(
        scene.createEntity({
            .name = "Still life camera",
            .transform = {.position = position, .rotation = rotationToward(position, {0.0F, 0.95F, 0.0F})}
    }),
        "Create still life camera");
    panda::expect(scene.setCamera(camera,
                                  panda::scene::PerspectiveCamera {.verticalFieldOfViewRadians = glm::radians(40.0F),
                                                                   .nearPlane = 0.02F,
                                                                   .farPlane = 100.0F}),
                  "Set still life camera lens");
    panda::expect(scene.setActiveCamera(camera), "Select still life camera");
}

void addStudioKeyLight(panda::scene::Scene& scene)
{
    static constexpr auto position = glm::vec3 {-0.9F, 2.4F, -1.2F};
    const auto light = panda::expect(
        scene.createEntity({
            .name = "Warm studio key",
            .transform = {.position = position, .rotation = rotationToward(position, {0.0F, 0.85F, 0.0F})}
    }),
        "Create studio key light");
    panda::expect(scene.setLight(light,
                                 panda::scene::SpotLight {
                                     .color = {1.0F, 0.9F, 0.78F},
                                     .intensity = 24.0F,
                                     .range = 5.0F,
                                     .innerConeAngleRadians = glm::radians(23.0F),
                                     .outerConeAngleRadians = glm::radians(35.0F),
                                     .shadow = panda::ShadowSettings {.resolution = 2048U}
    }),
                  "Set studio key light");
}

auto createStillLifeScene(const panda::Engine& engine,
                          const std::filesystem::path& assetRoot,
                          const std::optional<std::filesystem::path>& model) -> panda::scene::Scene
{
    auto scene = panda::scene::Scene {};
    addCamera(scene);
    addStudioKeyLight(scene);
    const auto table =
        panda::expect(panda::import::Importer::loadModel(engine, assetRoot, "assets/furniture/wooden-table.glb"),
                      "Import studio table");
    addModel(scene, table, {});
    const auto modelRoot = model ? std::filesystem::current_path() : assetRoot;
    const auto modelPath = model.value_or("assets/fruit/fruit-bowl.glb");
    const auto bowl =
        panda::expect(panda::import::Importer::loadModel(engine, modelRoot, modelPath), "Import still life model");
    addModel(scene,
             bowl,
             {
                 .position = {0.0F, tableTopHeight + 0.001F, 0.0F},
                 .scale = glm::vec3 {1.5F}
    });
    return scene;
}

auto loadApplicationScene(const panda::Engine& engine, const std::filesystem::path& path) -> panda::scene::Scene
{
    return panda::expect(panda::scene::loadScene(engine, path), "Load scene file");
}

void renderLoop(const panda::tools::Window& window, const panda::Engine& engine, panda::scene::Scene& scene)
{
    const auto& renderer = engine.getWindowRenderer();
    while (!window.shouldClose())
    {
        const auto extent = panda::expect(window.getFramebufferExtent(), "Read framebuffer size");
        if (extent.x == 0 || extent.y == 0)
        {
            panda::expect(panda::tools::Window::waitForInput(), "Wait while framebuffer is suspended");
            continue;
        }
        const auto aspectRatio = static_cast<float>(extent.x) / static_cast<float>(extent.y);
        const auto view = panda::expect(scene.createRenderView(aspectRatio), "Build the still life render view");
        const auto frame = panda::expect(renderer.render(view), "Render the still life");
        panda::expect(frame.status == panda::FrameResult::Status::Suspended ? panda::tools::Window::waitForInput()
                                                                            : window.processInput(),
                      "Process window input");
    }
}
}

auto run(std::span<char*> arguments) -> int
{
    const auto options = panda::expect(parseOptions(arguments), "Parse application arguments");
    const auto assetRoot = std::filesystem::path {PANDA_EXAMPLE_ASSET_ROOT};
    const auto window =
        panda::expect(panda::tools::Window::create({1280, 720}, "Panda - Still life studio"), "Create the window");
    const auto engine =
        panda::expect(panda::Engine::createWithSurface(window, {.applicationName = "Panda still life studio"}),
                      "Create the Engine");
    auto scene = options.load ? loadApplicationScene(engine, *options.load)
                              : createStillLifeScene(engine, assetRoot, options.model);
    if (options.save)
    {
        panda::expect(panda::scene::saveScene(scene, *options.save), "Save the scene file");
    }
    const auto environment = panda::expect(
        panda::import::Importer::loadEnvironment(engine, assetRoot, "assets/studio/brown_photostudio_02_4k.hdr"),
        "Load the studio environment");
    scene.setEnvironment(environment.lighting);
    scene.setSkybox(environment.skybox);
    renderLoop(window, engine, scene);
    return EXIT_SUCCESS;
}
}
