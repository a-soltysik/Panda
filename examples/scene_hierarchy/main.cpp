#include <cmath>
#include <cstdlib>
#include <exception>
#include <glm/ext/quaternion_trigonometric.hpp>
#include <glm/ext/vector_float3.hpp>
#include <glm/ext/vector_float4.hpp>
#include <glm/ext/vector_uint2.hpp>
#include <glm/geometric.hpp>
#include <glm/gtc/quaternion.hpp>
#include <iostream>
#include <memory>
#include <panda/Engine.hpp>
#include <panda/Stopwatch.hpp>
#include <panda/diagnostics/Assert.hpp>
#include <panda/diagnostics/log/Logger.hpp>
#include <panda/geometry/Cube.hpp>
#include <panda/math/Transform.hpp>
#include <panda/rendering/Camera.hpp>
#include <panda/rendering/FrameResult.hpp>
#include <panda/rendering/RenderView.hpp>
#include <panda/resources/Mesh.hpp>
#include <panda/scene/Entity.hpp>
#include <panda/scene/Scene.hpp>
#include <panda/submission/UploadBatch.hpp>
#include <panda/window/Window.hpp>
#include <tuple>

namespace
{
struct Articulation
{
    panda::scene::Entity upperArm;
    panda::scene::Entity lowerArmPivot;
};

auto uploadCube(const panda::Engine& engine) -> panda::resources::Mesh
{
    const auto geometry = panda::geometry::createCubeGeometry();
    const auto cube = panda::expect(engine.getResourceManager().createMeshForGeometry(geometry), "Create cube mesh");
    auto upload = engine.getSubmissionManager().createUploadBatch();
    panda::expect(upload.write(cube, geometry), "Upload cube geometry");
    std::ignore = panda::expect(upload.submit(), "Submit cube upload");
    return cube;
}

auto createObject(panda::scene::Scene& scene,
                  const panda::resources::Mesh& cube,
                  const char* name,
                  panda::math::Transform transform,
                  glm::vec4 tint) -> panda::scene::Entity
{
    const auto object = panda::expect(scene.createEntity({.name = name, .localTransform = transform}), "Create object");
    panda::expect(scene.setMesh(object, panda::scene::MeshComponent {.mesh = cube, .tint = tint}), "Attach cube mesh");
    return object;
}

void addCameraAndLight(panda::scene::Scene& scene)
{
    static constexpr auto cameraPosition = glm::vec3 {4.0F, 3.0F, 6.5F};
    const auto camera = panda::expect(
        scene.createEntity({
            .name = "Camera",
            .localTransform = {.position = cameraPosition,
                               .rotation = glm::quatLookAtRH(glm::normalize(-cameraPosition), {0.0F, 1.0F, 0.0F})}
    }),
        "Create camera");
    panda::expect(scene.setCamera(camera, panda::rendering::PerspectiveLens {.verticalFieldOfViewRadians = 0.72F}),
                  "Attach camera lens");
    panda::expect(scene.setActiveCamera(camera), "Select camera");
    const auto light = panda::expect(
        scene.createEntity(
            {.name = "Key light",
             .localTransform = {.rotation = glm::quatLookAtRH(glm::normalize(glm::vec3 {-0.45F, -0.8F, -0.4F}),
                                                              {0.0F, 1.0F, 0.0F})}}),
        "Create directional light");
    panda::expect(scene.setLight(light, panda::rendering::DirectionalLightSettings {}), "Attach directional light");
}

auto createHierarchy(panda::scene::Scene& scene, const panda::resources::Mesh& cube) -> Articulation
{
    static constexpr auto hubTint = glm::vec4 {0.94F, 0.52F, 0.16F, 1.0F};
    static constexpr auto upperBeamTint = glm::vec4 {0.12F, 0.68F, 0.88F, 1.0F};
    static constexpr auto lowerBeamTint = glm::vec4 {0.64F, 0.3F, 0.86F, 1.0F};
    static constexpr auto tipTint = glm::vec4 {0.96F, 0.34F, 0.22F, 1.0F};
    const auto root = panda::expect(scene.createEntity({.name = "Sculpture root"}), "Create root");
    const auto hub = createObject(scene,
                                  cube,
                                  "Hub",
                                  {
                                      .scale = {0.48F, 0.48F, 0.48F}
    },
                                  hubTint);
    panda::expect(scene.setParent(hub, root), "Parent hub to root");

    const auto upper = panda::expect(scene.createEntity({.name = "Upper arm"}), "Create upper arm");
    panda::expect(scene.setParent(upper, root), "Parent upper arm to root");
    const auto upperBar = createObject(scene,
                                       cube,
                                       "Upper beam",
                                       {
                                           .position = {0.62F, 0.0F,  0.0F },
                                           .scale = {1.32F, 0.14F, 0.14F}
    },
                                       upperBeamTint);
    panda::expect(scene.setParent(upperBar, upper), "Parent upper beam");

    const auto lowerArmPivot =
        panda::expect(scene.createEntity({.name = "Joint", .localTransform = {.position = {1.32F, 0.0F, 0.0F}}}),
                      "Create joint");
    panda::expect(scene.setParent(lowerArmPivot, upper), "Parent joint to upper arm");
    const auto lowerBar = createObject(scene,
                                       cube,
                                       "Lower beam",
                                       {
                                           .position = {0.48F, 0.0F,  0.0F },
                                           .scale = {1.02F, 0.12F, 0.12F}
    },
                                       lowerBeamTint);
    panda::expect(scene.setParent(lowerBar, lowerArmPivot), "Parent lower beam");
    const auto tip = createObject(scene,
                                  cube,
                                  "Tip",
                                  {
                                      .position = {1.02F, 0.0F, 0.0F},
                                      .scale = {0.4F,  0.4F, 0.4F}
    },
                                  tipTint);
    panda::expect(scene.setParent(tip, lowerArmPivot), "Parent tip to lower arm pivot");
    return {.upperArm = upper, .lowerArmPivot = lowerArmPivot};
}

void setLocalRotation(panda::scene::Scene& scene, const panda::scene::Entity& entity, float angle)
{
    auto transform = panda::expect(scene.getLocalTransform(entity), "Read arm transform");
    transform.rotation = glm::angleAxis(angle, glm::vec3 {0.0F, 0.0F, 1.0F});
    panda::expect(scene.setLocalTransform(entity, transform), "Animate arm");
}

void animate(panda::scene::Scene& scene, const Articulation& arms, float elapsedSeconds)
{
    setLocalRotation(scene, arms.upperArm, 0.62F * std::sin(elapsedSeconds * 0.9F));
    setLocalRotation(scene, arms.lowerArmPivot, 0.88F * std::sin((elapsedSeconds * 1.3F) + 0.7F));
}

void run(const panda::window::Window& window,
         const panda::Engine& engine,
         panda::scene::Scene& scene,
         const Articulation& arms)
{
    auto stopwatch = panda::Stopwatch {};
    stopwatch.start();
    auto elapsedSeconds = 0.0F;
    while (!panda::expect(window.shouldClose(), "Read window close flag"))
    {
        panda::expect(window.pollEvents(), "Poll window input");
        const auto extent = panda::expect(window.getFramebufferExtent(), "Read framebuffer size");
        if (extent.x == 0 || extent.y == 0)
        {
            panda::expect(window.waitForEvents(), "Wait while minimized");
            stopwatch.start();
            continue;
        }
        const auto frameElapsedSeconds = elapsedSeconds + stopwatch.getElapsedSeconds();
        animate(scene, arms, frameElapsedSeconds);
        auto view = panda::expect(scene.createRenderView(static_cast<float>(extent.x) / static_cast<float>(extent.y)),
                                  "Create Scene snapshot");
        const auto frame = panda::expect(engine.getWindowRenderer().beginFrame().and_then([&](auto&& scope) {
            return scope.render(view);
        }),
                                         "Render sculpture");
        const auto presentation = panda::expect(frame.presentation, "Request sculpture presentation");
        if (presentation == panda::rendering::PresentationStatus::Suspended)
        {
            panda::expect(window.waitForEvents(), "Wait while rendering is suspended");
            stopwatch.start();
        }
        else
        {
            elapsedSeconds = frameElapsedSeconds;
            stopwatch.start();
        }
    }
}
}

auto main() -> int
{
    try
    {
        std::ignore = panda::log::Logger::instance().addSink(std::make_unique<panda::log::StreamSink>(std::clog));
        const auto window =
            panda::expect(panda::window::Window::create({1280, 720}, "Panda - Scene hierarchy"), "Create window");
        const auto engine =
            panda::expect(panda::Engine::createWithSurface(window, {.applicationName = "Panda scene hierarchy"}),
                          "Create Engine");
        panda::expect(engine.getFeatures().windowRenderingEnabled, "Window rendering is not enabled");
        auto scene = panda::scene::Scene {};
        addCameraAndLight(scene);
        const auto cube = uploadCube(engine);
        const auto arms = createHierarchy(scene, cube);
        run(window, engine, scene, arms);
        return EXIT_SUCCESS;
    }
    catch (const std::exception& error)
    {
        panda::panic(error.what());
    }
}
