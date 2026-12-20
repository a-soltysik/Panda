#include <array>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <exception>
#include <expected>
#include <glm/ext/quaternion_trigonometric.hpp>
#include <glm/ext/vector_float3.hpp>
#include <glm/ext/vector_float4.hpp>
#include <glm/ext/vector_uint2.hpp>
#include <glm/geometric.hpp>
#include <glm/gtc/constants.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/trigonometric.hpp>
#include <iostream>
#include <memory>
#include <panda/Engine.hpp>
#include <panda/Error.hpp>
#include <panda/diagnostics/Assert.hpp>
#include <panda/diagnostics/log/Logger.hpp>
#include <panda/geometry/Cube.hpp>
#include <panda/geometry/Geometry.hpp>
#include <panda/geometry/Plane.hpp>
#include <panda/geometry/Sphere.hpp>
#include <panda/math/Transform.hpp>
#include <panda/physics/World.hpp>
#include <panda/physics/scene/SceneBinding.hpp>
#include <panda/rendering/Camera.hpp>
#include <panda/rendering/FrameResult.hpp>
#include <panda/rendering/RenderView.hpp>
#include <panda/resources/Mesh.hpp>
#include <panda/scene/Entity.hpp>
#include <panda/scene/Scene.hpp>
#include <panda/submission/UploadBatch.hpp>
#include <panda/window/Window.hpp>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

namespace
{
constexpr auto targetHeight = 2.4F;
constexpr auto pendulumRestGap = 0.1F;
constexpr auto pendulumHalfLength = (targetHeight - pendulumRestGap) / 2.0F;
constexpr auto pendulumHalfExtents = glm::vec3 {0.12F, pendulumHalfLength, 0.18F};
constexpr auto pendulumPeriod = 4.0;
constexpr auto ballRadius = 0.24F;
constexpr auto ballClearance = 0.04F;

struct SceneMeshes
{
    panda::resources::Mesh sphere;
    panda::resources::Mesh floor;
    panda::resources::Mesh pendulum;
};

struct Ball
{
    panda::physics::Body body;
    glm::vec3 initialPosition;
};

struct Demo
{
    panda::scene::Scene scene;
    panda::physics::World world;
    panda::physics::scene::SceneBinding binding {
        panda::expect(panda::physics::scene::SceneBinding::create(world, scene), "Create Scene binding")};
    panda::scene::Entity pendulum;
    std::vector<Ball> balls;
    double simulationTimeSeconds {};
    std::uint32_t cycle {};
};

auto createSceneMeshes(const panda::Engine& engine) -> SceneMeshes
{
    auto sphereGeometry = panda::expect(panda::geometry::createSphereGeometry(), "Create sphere geometry");
    constexpr auto sphereDiameter = 2.0F * ballRadius;
    for (auto& vertex : sphereGeometry.vertices)
    {
        vertex.position *= sphereDiameter;
    }
    const auto floorGeometry = panda::geometry::createPlaneGeometry();
    auto pendulumGeometry = panda::geometry::createCubeGeometry();
    static constexpr auto pendulumSize = 2.0F * pendulumHalfExtents;
    for (auto& vertex : pendulumGeometry.vertices)
    {
        vertex.position *= pendulumSize;
    }
    auto meshes = SceneMeshes {
        .sphere =
            panda::expect(engine.getResourceManager().createMeshForGeometry(sphereGeometry), "Create sphere mesh"),
        .floor = panda::expect(engine.getResourceManager().createMeshForGeometry(floorGeometry), "Create floor mesh"),
        .pendulum =
            panda::expect(engine.getResourceManager().createMeshForGeometry(pendulumGeometry), "Create pendulum mesh")};
    auto upload = engine.getSubmissionManager().createUploadBatch();
    panda::expect(upload.write(meshes.sphere, sphereGeometry), "Upload sphere mesh");
    panda::expect(upload.write(meshes.floor, floorGeometry), "Upload floor mesh");
    panda::expect(upload.write(meshes.pendulum, pendulumGeometry), "Upload pendulum mesh");
    std::ignore = panda::expect(upload.submit(), "Submit geometry upload");
    return meshes;
}

auto createObject(panda::scene::Scene& scene,
                  panda::resources::Mesh mesh,
                  glm::vec4 tint,
                  panda::math::Transform transform,
                  std::string name) -> panda::scene::Entity
{
    const auto entity = panda::expect(scene.createEntity({.name = std::move(name), .localTransform = transform}),
                                      "Create scene object");
    panda::expect(scene.setMesh(entity, panda::scene::MeshComponent {.mesh = std::move(mesh), .tint = tint}),
                  "Attach scene mesh");
    return entity;
}

void setupScene(Demo& demo, const SceneMeshes& meshes)
{
    static constexpr auto trackTint = glm::vec4 {0.72F, 0.76F, 0.82F, 1.0F};
    const auto cameraPosition = glm::vec3 {2.4F, 2.8F, 7.5F};
    const auto cameraTarget = glm::vec3 {0.0F, 1.0F, 0.0F};
    const auto camera = panda::expect(
        demo.scene.createEntity({
            .name = "Camera",
            .localTransform = {.position = cameraPosition,
                               .rotation = glm::quatLookAtRH(glm::normalize(cameraTarget - cameraPosition),
                               {0.0F, 1.0F, 0.0F})}
    }),
        "Create camera");
    panda::expect(
        demo.scene.setCamera(camera,
                             panda::rendering::PerspectiveLens {.verticalFieldOfViewRadians = glm::radians(33.0F)}),
        "Attach camera lens");
    panda::expect(demo.scene.setActiveCamera(camera), "Select camera");
    const auto light = panda::expect(
        demo.scene.createEntity(
            {.name = "Key light",
             .localTransform = {.rotation = glm::quatLookAtRH(glm::normalize(glm::vec3 {0.45F, -0.8F, -0.5F}),
                                                              {0.0F, 1.0F, 0.0F})}}),
        "Create directional light");
    panda::expect(demo.scene.setLight(light, panda::rendering::DirectionalLightSettings {}),
                  "Attach directional light");
    std::ignore = createObject(demo.scene,
                               meshes.floor,
                               trackTint,
                               {
                                   .position = {0.0F, -0.04F, 0.0F},
                                   .scale = {8.0F, 1.0F,   8.0F}
    },
                               "Track");
}

auto pendulumPose(double time) -> panda::physics::Pose
{
    static constexpr auto swingDegrees = 40.0F;
    static constexpr auto swingRadians = glm::radians(swingDegrees);
    const auto phase = glm::two_pi<double>() * std::fmod(time, pendulumPeriod) / pendulumPeriod;
    const auto angle = swingRadians * static_cast<float>(std::sin(phase));
    const auto direction = glm::vec3 {std::sin(angle), -std::cos(angle), 0.0F};
    const auto position = glm::vec3 {0.0F, targetHeight, 0.0F} + direction * pendulumHalfExtents.y;
    const auto rotation = glm::angleAxis(angle, glm::vec3 {0.0F, 0.0F, 1.0F});
    return {.position = position, .rotation = rotation};
}

void createPendulum(Demo& demo, const SceneMeshes& meshes)
{
    static constexpr auto pendulumTint = glm::vec4 {0.94F, 0.55F, 0.17F, 1.0F};
    const auto pose = pendulumPose(0.0);
    demo.pendulum = createObject(demo.scene,
                                 meshes.pendulum,
                                 pendulumTint,
                                 {.position = pose.position, .rotation = pose.rotation},
                                 "Pendulum");
    const auto body =
        panda::expect(demo.world.createBody({.type = panda::physics::BodyType::Kinematic,
                                             .shape = panda::physics::BoxShape {.halfExtents = pendulumHalfExtents},
                                             .pose = pose}),
                      "Create kinematic pendulum");
    panda::expect(demo.binding.bind(body, demo.pendulum), "Bind pendulum to Scene");
}

void createBall(Demo& demo,
                const SceneMeshes& meshes,
                const glm::vec4& tint,
                glm::vec3 position,
                panda::scene::MaterialId materialId)
{
    static constexpr auto ballRestitution = 0.18F;
    static constexpr auto ballFriction = 0.72F;
    const auto entity =
        panda::expect(demo.scene.createEntity({.name = "Ball", .localTransform = {.position = position}}),
                      "Create ball");
    panda::expect(
        demo.scene.setMesh(entity,
                           panda::scene::MeshComponent {.mesh = meshes.sphere, .tint = tint, .materialId = materialId}),
        "Attach glossy sphere mesh");
    const auto body = panda::expect(demo.world.createBody({.shape = panda::physics::SphereShape {.radius = ballRadius},
                                                           .pose = {.position = position},
                                                           .restitution = ballRestitution,
                                                           .friction = ballFriction}),
                                    "Create dynamic ball");
    panda::expect(demo.binding.bind(body, entity), "Bind ball to Scene");
    demo.balls.push_back({.body = body, .initialPosition = position});
}

void createBalls(Demo& demo, const SceneMeshes& meshes)
{
    static constexpr auto ballTints = std::array {
        glm::vec4 {0.12F, 0.52F, 0.92F, 1.0F},
        glm::vec4 {0.94F, 0.25F, 0.22F, 1.0F},
        glm::vec4 {0.22F, 0.76F, 0.43F, 1.0F},
        glm::vec4 {0.96F, 0.68F, 0.12F, 1.0F},
        glm::vec4 {0.62F, 0.31F, 0.87F, 1.0F},
        glm::vec4 {0.12F, 0.77F, 0.78F, 1.0F},
    };
    auto ballMaterial = panda::rendering::Material {};
    ballMaterial.metallic = 0.15F;
    ballMaterial.roughness = 0.14F;
    const auto materialId = panda::expect(demo.scene.createMaterial(ballMaterial), "Register glossy ball material");
    static constexpr auto ballSpacing = (2.0F * ballRadius) + ballClearance;
    static constexpr auto rowHalfWidth = static_cast<float>(ballTints.size() - 1U) * ballSpacing / 2.0F;
    for (auto index = std::size_t {}; index < ballTints.size(); ++index)
    {
        const auto x = -rowHalfWidth + (static_cast<float>(index) * ballSpacing);
        createBall(demo, meshes, ballTints[index], {x, ballRadius, 0.0F}, materialId);
    }
}

void setupDemo(Demo& demo, const SceneMeshes& meshes)
{
    setupScene(demo, meshes);
    std::ignore = panda::expect(
        demo.world.createBody({.type = panda::physics::BodyType::Static, .shape = panda::physics::PlaneShape {}}),
        "Create static track plane");
    createPendulum(demo, meshes);
    createBalls(demo, meshes);
}

auto prepareStep(Demo& demo, double simulationTimeSeconds) -> panda::Result<void>
{
    const auto cycle = static_cast<std::uint32_t>(simulationTimeSeconds / pendulumPeriod);
    if (cycle != demo.cycle)
    {
        for (const auto& ball : demo.balls)
        {
            if (auto reset = demo.world.teleport(ball.body, {.position = ball.initialPosition}); !reset)
            {
                return reset;
            }
        }
        demo.cycle = cycle;
    }

    const auto target = pendulumPose(simulationTimeSeconds);
    return demo.scene.setLocalTransform(demo.pendulum, {.position = target.position, .rotation = target.rotation});
}

auto stepDemo(Demo& demo) -> panda::Result<void>
{
    const auto fixedTimeStep = demo.world.getFixedTimeStep();
    if (!fixedTimeStep)
    {
        return std::unexpected(fixedTimeStep.error());
    }
    const auto simulationTimeSeconds = demo.simulationTimeSeconds + static_cast<double>(fixedTimeStep->count());
    if (auto prepared = prepareStep(demo, simulationTimeSeconds); !prepared)
    {
        return std::unexpected(prepared.error());
    }
    auto result = demo.binding.step();
    demo.simulationTimeSeconds = simulationTimeSeconds;
    return result;
}

auto renderFrame(const panda::Engine& engine, panda::scene::Scene& scene, glm::uvec2 extent)
    -> panda::Result<panda::window::Window::LoopAction>
{
    auto view = scene.createRenderView(static_cast<float>(extent.x) / static_cast<float>(extent.y));
    if (!view)
    {
        return std::unexpected {view.error()};
    }
    const auto frame = engine.getWindowRenderer().beginFrame().and_then([&](auto&& scope) {
        return scope.render(*view);
    });
    if (!frame)
    {
        return std::unexpected {frame.error()};
    }
    if (!frame->presentation)
    {
        return std::unexpected {frame->presentation.error()};
    }
    return panda::window::Window::LoopAction::Continue;
}

void run(const panda::window::Window& window, const panda::Engine& engine, const SceneMeshes& meshes)
{
    auto demo = Demo {};
    setupDemo(demo, meshes);
    panda::expect(window.runLoop([&](panda::window::Window::FrameInfo frame) {
        return demo.world
            .update(std::chrono::duration<double> {frame.deltaSeconds},
                    [&] {
                        return stepDemo(demo);
                    })
            .and_then([&] {
                return renderFrame(engine, demo.scene, frame.framebufferExtent);
            });
    }),
                  "Run physics demo");
}
}

auto main() -> int
{
    try
    {
        std::ignore = panda::log::Logger::instance().addSink(std::make_unique<panda::log::StreamSink>(std::clog));
        const auto window =
            panda::expect(panda::window::Window::create({1280, 720}, "Panda - Physics demo"), "Create window");
        const auto engine =
            panda::expect(panda::Engine::createWithSurface(window, {.applicationName = "Panda physics demo"}),
                          "Create Engine");
        panda::expect(engine.getFeatures().windowRenderingEnabled, "Window rendering is not enabled");
        const auto meshes = createSceneMeshes(engine);
        run(window, engine, meshes);
        return EXIT_SUCCESS;
    }
    catch (const std::exception& error)
    {
        panda::panic(error.what());
    }
}
