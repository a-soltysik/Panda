#include "ApplicationScene.hpp"

#include <expected>
#include <filesystem>
#include <format>
#include <glm/ext/quaternion_float.hpp>
#include <glm/ext/vector_float3.hpp>
#include <glm/geometric.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/trigonometric.hpp>
#include <optional>
#include <panda/Error.hpp>
#include <panda/diagnostics/Assert.hpp>
#include <panda/diagnostics/log/Logger.hpp>
#include <panda/import/Import.hpp>
#include <panda/math/Transform.hpp>
#include <panda/rendering/Camera.hpp>
#include <panda/rendering/RenderView.hpp>
#include <panda/scene/Scene.hpp>
#include <panda/scene/io/SceneFile.hpp>

#include "ApplicationOptions.hpp"

namespace panda::application
{
using panda::math::Transform;

namespace
{
constexpr auto tableTopHeight = 0.7994F;

void reportImportWarnings(const import::ImportedAsset& asset)
{
    for (const auto& warning : asset.getWarnings())
    {
        log::warning(
            "Model import: {}",
            warning.selector.empty() ? warning.message : std::format("{}: {}", warning.selector, warning.message));
    }
}

void addModel(scene::Scene& scene, const import::ImportedAsset& asset, const Transform& transform)
{
    reportImportWarnings(asset);
    const auto root = expect(asset.instantiate(scene), "Add imported scene model").root;
    expect(scene.setLocalTransform(root, transform), "Place imported scene model");
}

auto rotationToward(glm::vec3 position, glm::vec3 target) -> glm::quat
{
    return glm::quatLookAtRH(glm::normalize(target - position), glm::vec3 {0.0F, 1.0F, 0.0F});
}

void addCamera(scene::Scene& scene)
{
    static constexpr auto position = glm::vec3 {0.68F, 1.52F, 0.9F};
    const auto camera = expect(
        scene.createEntity({
            .name = "Still life camera",
            .localTransform = {.position = position, .rotation = rotationToward(position, {0.25F, 0.95F, 0.0F})}
    }),
        "Create still life camera");
    expect(scene.setCamera(camera,
                           panda::rendering::PerspectiveLens {.verticalFieldOfViewRadians = glm::radians(40.0F),
                                                              .nearPlane = 0.02F,
                                                              .farPlane = 100.0F}),
           "Set still life camera lens");
    expect(scene.setActiveCamera(camera), "Select still life camera");
}

void addStudioKeyLight(scene::Scene& scene)
{
    static constexpr auto position = glm::vec3 {-0.9F, 2.4F, -1.2F};
    const auto light = expect(
        scene.createEntity({
            .name = "Warm studio key",
            .localTransform = {.position = position, .rotation = rotationToward(position, {0.0F, 0.85F, 0.0F})}
    }),
        "Create studio key light");
    expect(scene.setLight(light,
                          panda::rendering::SpotLightSettings {
                              .color = {1.0F, 0.9F, 0.78F},
                              .intensity = 24.0F,
                              .rangeMeters = 5.0F,
                              .innerConeAngleRadians = glm::radians(23.0F),
                              .outerConeAngleRadians = glm::radians(35.0F),
                              .shadow = panda::rendering::ShadowSettings {.resolution = 2048U}
    }),
           "Set studio key light");
}

auto loadInitialModel(const Engine& engine,
                      const std::filesystem::path& assetRoot,
                      const std::optional<std::filesystem::path>& model) -> Result<import::ImportedAsset>
{
    const auto modelRoot = model ? std::filesystem::current_path() : assetRoot;
    const auto modelPath = model.value_or("assets/fruit/fruit-bowl.glb");
    return import::loadModel(engine, modelRoot, modelPath);
}

auto createStillLifeScene(const Engine& engine,
                          const std::filesystem::path& assetRoot,
                          const std::optional<std::filesystem::path>& model) -> Result<scene::Scene>
{
    auto scene = scene::Scene {};
    addCamera(scene);
    addStudioKeyLight(scene);
    const auto table =
        expect(import::loadModel(engine, assetRoot, "assets/furniture/wooden-table.glb"), "Import studio table");
    addModel(scene, table, {});
    const auto bowl = loadInitialModel(engine, assetRoot, model);
    if (!bowl)
    {
        return std::unexpected {bowl.error()};
    }
    addModel(scene,
             *bowl,
             {
                 .position = {0.0F, tableTopHeight + 0.001F, 0.0F},
                 .scale = glm::vec3 {1.5F}
    });
    return scene;
}
}

auto createApplicationScene(const Engine& engine,
                            const ApplicationOptions& options,
                            const std::filesystem::path& assetRoot) -> Result<scene::Scene>
{
    return options.load ? scene::io::loadScene(engine, *options.load)
                        : createStillLifeScene(engine, assetRoot, options.model);
}

void applyStudioEnvironment(const Engine& engine, const std::filesystem::path& assetRoot, scene::Scene& scene)
{
    const auto environment =
        expect(import::loadEnvironment(engine, assetRoot, "assets/studio/brown_photostudio_02_4k.hdr"),
               "Load the studio environment");
    expect(scene.setEnvironment(environment.lighting), "Set studio environment lighting");
    expect(scene.setSkybox(environment.skybox), "Set studio skybox");
}
}
