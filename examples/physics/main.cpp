#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdlib>
#include <exception>
#include <expected>
#include <glm/ext/quaternion_trigonometric.hpp>
#include <glm/ext/vector_float3.hpp>
#include <glm/ext/vector_float4.hpp>
#include <glm/ext/vector_uint2.hpp>
#include <glm/geometric.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/trigonometric.hpp>
#include <iostream>
#include <memory>
#include <panda/Engine.hpp>
#include <panda/base/Error.hpp>
#include <panda/diagnostics/Assert.hpp>
#include <panda/diagnostics/Logger.hpp>
#include <panda/geometry/Cube.hpp>
#include <panda/geometry/Geometry.hpp>
#include <panda/geometry/Plane.hpp>
#include <panda/geometry/Sphere.hpp>
#include <panda/math/Transform.hpp>
#include <panda/physics/FixedStepAccumulator.hpp>
#include <panda/physics/PhysicsWorld.hpp>
#include <panda/physics/SceneBinding.hpp>
#include <panda/rendering/FrameResult.hpp>
#include <panda/rendering/RenderView.hpp>
#include <panda/resources/Mesh.hpp>
#include <panda/resources/ResourceManager.hpp>
#include <panda/scene/Entity.hpp>
#include <panda/scene/Scene.hpp>
#include <panda/submission/CompletionPoint.hpp>
#include <panda/submission/SubmissionManager.hpp>
#include <panda/submission/UploadBatch.hpp>
#include <panda/tools/Stopwatch.hpp>
#include <panda/tools/gui/Window.hpp>
#include <string>
#include <tuple>
#include <utility>

namespace
{
constexpr auto hammerPivot = glm::vec3 {0.0F, 4.4F, 0.0F};
constexpr auto hammerHandleHalfExtents = glm::vec3 {0.12F, 1.75F, 0.12F};
constexpr auto hammerHeadHalfExtents = glm::vec3 {0.85F, 0.22F, 1.8F};
constexpr auto hammerSupportHalfExtents = glm::vec3 {1.1F, 0.14F, 0.18F};
constexpr auto endStopHalfExtents = glm::vec3 {0.25F, 1.2F, 3.4F};
constexpr auto hammerHandleCenterOffset = 1.75F;
constexpr auto hammerHeadCenterOffset = 3.55F;
constexpr auto hammerSwingRange = 0.75F;
constexpr auto poolColumns = std::size_t {8};
constexpr auto poolRows = std::size_t {6};
constexpr auto ballRadius = 0.5F;
constexpr auto hammerSupportTint = glm::vec4 {0.24F, 0.28F, 0.34F, 1.0F};

auto createAccumulator(const panda::physics::PhysicsWorld& world) -> panda::physics::FixedStepAccumulator
{
    static constexpr auto maximumCatchUpSteps = std::size_t {5};
    const auto fixedStep = panda::expect(world.getFixedTimeStep(), "Read fixed time step");
    return panda::expect(panda::physics::FixedStepAccumulator::create(fixedStep, maximumCatchUpSteps),
                         "Create fixed-step accumulator");
}

auto createScaledCubeGeometry(glm::vec3 halfExtents) -> panda::Geometry
{
    static constexpr auto cubeScaleFactor = 2.0F;
    static constexpr auto geometryTolerance = 0.0001F;
    auto geometry = panda::createCubeGeometry();
    for (auto& vertex : geometry.vertices)
    {
        vertex.position *= cubeScaleFactor * halfExtents;
    }
    const auto hasColliderCorner = std::ranges::any_of(geometry.vertices, [halfExtents](const auto& vertex) {
        const auto absolutePosition = glm::abs(vertex.position);
        return std::abs(absolutePosition.x - halfExtents.x) <= geometryTolerance &&
               std::abs(absolutePosition.y - halfExtents.y) <= geometryTolerance &&
               std::abs(absolutePosition.z - halfExtents.z) <= geometryTolerance;
    });
    panda::expect(hasColliderCorner, "Scaled hammer mesh does not match its collider extents");
    return geometry;
}

auto getHammerPose(float angle, float localHeight) -> panda::physics::Pose
{
    const auto vertical = glm::vec3 {glm::sin(angle), -glm::cos(angle), 0.0F};
    return {.position = hammerPivot + localHeight * vertical,
            .rotation = glm::angleAxis(angle, glm::vec3 {0.0F, 0.0F, 1.0F})};
}

void submitGeometry(const panda::Engine& engine, panda::UploadBatch& batch)
{
    const auto completion = panda::expect(batch.submit(), "Submit geometry upload");
    const auto status = panda::expect(engine.getSubmissionManager().wait(completion, std::chrono::seconds {10}),
                                      "Wait for geometry upload");
    panda::expect(status == panda::WaitStatus::Completed, "Geometry upload did not complete");
}

struct Meshes
{
    panda::Mesh sphere;
    panda::Mesh ground;
    panda::Mesh hammerHandle;
    panda::Mesh hammerHead;
    panda::Mesh hammerSupport;
    panda::Mesh endStop;
};

struct Demo
{
    panda::scene::Scene scene;
    panda::physics::PhysicsWorld world;
    panda::physics::SceneBinding binding {
        panda::expect(panda::physics::SceneBinding::create(world, scene), "Create Scene binding")};
    panda::scene::Entity hammerHandle;
    panda::scene::Entity hammerHead;
    panda::physics::FixedStepAccumulator accumulator {createAccumulator(world)};
    float simulationTime {};
};

auto createMeshes(const panda::Engine& engine) -> Meshes
{
    const auto sphereGeometry = panda::expect(panda::createSphereGeometry(), "Create sphere geometry");
    const auto groundGeometry = panda::createPlaneGeometry();
    const auto hammerHandleGeometry = createScaledCubeGeometry(hammerHandleHalfExtents);
    const auto hammerHeadGeometry = createScaledCubeGeometry(hammerHeadHalfExtents);
    const auto hammerSupportGeometry = createScaledCubeGeometry(hammerSupportHalfExtents);
    const auto endStopGeometry = createScaledCubeGeometry(endStopHalfExtents);
    auto meshes = Meshes {
        .sphere =
            panda::expect(engine.getResourceManager().createMeshFromGeometry(sphereGeometry), "Create sphere mesh"),
        .ground =
            panda::expect(engine.getResourceManager().createMeshFromGeometry(groundGeometry), "Create ground mesh"),
        .hammerHandle = panda::expect(engine.getResourceManager().createMeshFromGeometry(hammerHandleGeometry),
                                      "Create hammer handle mesh"),
        .hammerHead = panda::expect(engine.getResourceManager().createMeshFromGeometry(hammerHeadGeometry),
                                    "Create hammer head mesh"),
        .hammerSupport = panda::expect(engine.getResourceManager().createMeshFromGeometry(hammerSupportGeometry),
                                       "Create hammer support mesh"),
        .endStop = panda::expect(engine.getResourceManager().createMeshFromGeometry(endStopGeometry),
                                 "Create ball stop mesh")};
    auto batch = panda::expect(engine.getSubmissionManager().createUploadBatch(), "Create geometry upload batch");
    panda::expect(batch.write(meshes.sphere, sphereGeometry), "Upload sphere geometry");
    panda::expect(batch.write(meshes.ground, groundGeometry), "Upload ground geometry");
    panda::expect(batch.write(meshes.hammerHandle, hammerHandleGeometry), "Upload hammer handle mesh");
    panda::expect(batch.write(meshes.hammerHead, hammerHeadGeometry), "Upload hammer head mesh");
    panda::expect(batch.write(meshes.hammerSupport, hammerSupportGeometry), "Upload hammer support mesh");
    panda::expect(batch.write(meshes.endStop, endStopGeometry), "Upload ball stop mesh");
    submitGeometry(engine, batch);
    return meshes;
}

auto createObject(panda::scene::Scene& scene,
                  panda::scene::MeshInstance mesh,
                  panda::Transform transform = {},
                  std::string name = {}) -> panda::scene::Entity
{
    const auto entity =
        panda::expect(scene.createEntity({.name = std::move(name), .transform = transform}), "Create scene object");
    panda::expect(scene.setMesh(entity, std::move(mesh)), "Attach scene mesh");
    return entity;
}

void setupScene(panda::scene::Scene& scene, const Meshes& meshes)
{
    static constexpr auto cameraFieldOfView = 50.0F;
    static constexpr auto cameraPosition = glm::vec3 {6.0F, 5.0F, 9.0F};
    const auto camera = panda::expect(scene.createEntity({
                                          .name = "Camera",
                                          .transform = {.position = cameraPosition,
                                                        .rotation = glm::quatLookAtRH(glm::normalize(-cameraPosition),
                                                        glm::vec3 {0.0F, 1.0F, 0.0F})}
    }),
                                      "Create camera");
    panda::expect(scene.setCamera(
                      camera,
                      panda::scene::PerspectiveCamera {.verticalFieldOfViewRadians = glm::radians(cameraFieldOfView)}),
                  "Attach camera lens");
    panda::expect(scene.setActiveCamera(camera), "Select camera");
    const auto light = panda::expect(
        scene.createEntity({.name = "Sun",
                            .transform = {.rotation = glm::quatLookAtRH(glm::normalize(glm::vec3 {0.4F, -0.8F, 0.5F}),
                                                                        glm::vec3 {0.0F, 1.0F, 0.0F})}}),
        "Create light");
    panda::expect(scene.setLight(light, panda::scene::DirectionalLight {.shadow = panda::ShadowSettings {}}),
                  "Attach directional light");
    const auto ground = createObject(scene,
                                     panda::scene::MeshInstance {
                                         .mesh = meshes.ground
    },
                                     {.position = {0.0F, -0.05F, 0.0F}, .scale = {20.0F, 1.0F, 20.0F}},
                                     "Ground");
    static_cast<void>(ground);
}

void createStaticCollider(Demo& demo)
{
    static_cast<void>(panda::expect(
        demo.world.createBody({.type = panda::physics::BodyType::Static, .shape = panda::physics::PlaneShape {}}),
        "Create floor collider"));
}

void createEndStop(Demo& demo, const Meshes& meshes)
{
    static constexpr auto bumperPosition = glm::vec3 {4.3F, 1.2F, 0.0F};
    const auto wall = createObject(demo.scene,
                                   panda::scene::MeshInstance {.mesh = meshes.endStop, .tint = hammerSupportTint},
                                   {.position = bumperPosition},
                                   "Ball end stop");
    const auto body =
        panda::expect(demo.world.createBody({.type = panda::physics::BodyType::Static,
                                             .shape = panda::physics::BoxShape {.halfExtents = endStopHalfExtents},
                                             .pose = {.position = bumperPosition}}),
                      "Create ball end stop");
    panda::expect(demo.binding.bind(body, wall), "Bind ball end stop");
}

void createPendulumSupport(Demo& demo, const Meshes& meshes)
{
    const auto support =
        createObject(demo.scene,
                     panda::scene::MeshInstance {.mesh = meshes.hammerSupport, .tint = hammerSupportTint},
                     {.position = hammerPivot},
                     "Pendulum support");
    const auto body = panda::expect(
        demo.world.createBody({.type = panda::physics::BodyType::Static,
                               .shape = panda::physics::BoxShape {.halfExtents = hammerSupportHalfExtents},
                               .pose = {.position = hammerPivot}}),
        "Create pendulum support");
    panda::expect(demo.binding.bind(body, support), "Bind pendulum support");
}

void createKinematicHammer(Demo& demo, const Meshes& meshes)
{
    static constexpr auto hammerHandleTint = glm::vec4 {0.5F, 0.24F, 0.08F, 1.0F};
    static constexpr auto hammerHeadTint = glm::vec4 {0.72F, 0.76F, 0.82F, 1.0F};
    static constexpr auto initialAngle = -hammerSwingRange;
    const auto initialHandlePose = getHammerPose(initialAngle, hammerHandleCenterOffset);
    const auto initialHeadPose = getHammerPose(initialAngle, hammerHeadCenterOffset);
    demo.hammerHandle = createObject(demo.scene,
                                     panda::scene::MeshInstance {.mesh = meshes.hammerHandle, .tint = hammerHandleTint},
                                     {.position = initialHandlePose.position, .rotation = initialHandlePose.rotation},
                                     "Hammer handle");
    demo.hammerHead = createObject(demo.scene,
                                   panda::scene::MeshInstance {.mesh = meshes.hammerHead, .tint = hammerHeadTint},
                                   {.position = initialHeadPose.position, .rotation = initialHeadPose.rotation},
                                   "Hammer head");
    const auto handleBody =
        panda::expect(demo.world.createBody({.type = panda::physics::BodyType::Kinematic,
                                             .shape = panda::physics::BoxShape {.halfExtents = hammerHandleHalfExtents},
                                             .pose = initialHandlePose}),
                      "Create kinematic hammer handle");
    const auto headBody =
        panda::expect(demo.world.createBody({.type = panda::physics::BodyType::Kinematic,
                                             .shape = panda::physics::BoxShape {.halfExtents = hammerHeadHalfExtents},
                                             .pose = initialHeadPose}),
                      "Create kinematic hammer head");
    panda::expect(demo.binding.bind(handleBody, demo.hammerHandle), "Bind hammer handle");
    panda::expect(demo.binding.bind(headBody, demo.hammerHead), "Bind hammer head");
}

void createDynamicBall(Demo& demo, const Meshes& meshes, glm::vec3 position, glm::vec4 tint)
{
    static constexpr auto ballFriction = 0.45F;
    static constexpr auto ballRestitution = 0.7F;
    const auto ball = createObject(demo.scene,
                                   panda::scene::MeshInstance {.mesh = meshes.sphere, .tint = tint},
                                   {.position = position});
    const auto ballBody =
        panda::expect(demo.world.createBody({.shape = panda::physics::SphereShape {.radius = ballRadius},
                                             .pose = {.position = position},
                                             .restitution = ballRestitution,
                                             .friction = ballFriction}),
                      "Create dynamic sphere collider");
    panda::expect(demo.binding.bind(ballBody, ball), "Bind dynamic sphere");
}

void createShowcaseBallRow(Demo& demo, const Meshes& meshes, std::size_t row)
{
    static constexpr auto poolSpacing = 2.0F * ballRadius;
    static constexpr auto poolStartX = -static_cast<float>(poolColumns - 1) * poolSpacing / 2.0F;
    static constexpr auto poolStartZ = -static_cast<float>(poolRows - 1) * poolSpacing / 2.0F;
    static constexpr auto poolTints = std::array {
        glm::vec4 {0.2F,  0.55F, 1.0F,  1.0F},
        glm::vec4 {1.0F,  0.68F, 0.15F, 1.0F},
        glm::vec4 {0.25F, 0.9F,  0.5F,  1.0F},
    };
    const auto rowOffset = static_cast<float>(row) * poolSpacing;
    for (auto column = std::size_t {}; column < poolColumns; ++column)
    {
        const auto columnOffset = static_cast<float>(column) * poolSpacing;
        const auto position = glm::vec3 {poolStartX + columnOffset, ballRadius, poolStartZ + rowOffset};
        createDynamicBall(demo, meshes, position, poolTints.at(column % poolTints.size()));
    }
}

void createShowcaseBalls(Demo& demo, const Meshes& meshes)
{
    for (auto row = std::size_t {}; row < poolRows; ++row)
    {
        createShowcaseBallRow(demo, meshes, row);
    }
}

void setupDemo(Demo& demo, const Meshes& meshes)
{
    setupScene(demo.scene, meshes);
    createStaticCollider(demo);
    createEndStop(demo, meshes);
    createPendulumSupport(demo, meshes);
    createKinematicHammer(demo, meshes);
    createShowcaseBalls(demo, meshes);
}

auto setEntityPose(panda::scene::Scene& scene, const panda::scene::Entity& entity, const panda::physics::Pose& pose)
    -> panda::Result<void>
{
    auto transform = scene.getLocalTransform(entity);
    if (!transform)
    {
        return std::unexpected(transform.error());
    }
    transform->position = pose.position;
    transform->rotation = pose.rotation;
    return scene.setLocalTransform(entity, *transform);
}

auto advanceOneStep(Demo& demo) -> panda::Result<void>
{
    static constexpr auto hammerSwingRate = 1.8F;
    demo.simulationTime += demo.accumulator.getFixedTimeStep();
    const auto angle = -hammerSwingRange * glm::cos(demo.simulationTime * hammerSwingRate);
    const auto handlePose = getHammerPose(angle, hammerHandleCenterOffset);
    const auto headPose = getHammerPose(angle, hammerHeadCenterOffset);
    if (auto result = setEntityPose(demo.scene, demo.hammerHandle, handlePose); !result)
    {
        return std::unexpected(result.error());
    }
    if (auto result = setEntityPose(demo.scene, demo.hammerHead, headPose); !result)
    {
        return std::unexpected(result.error());
    }
    return demo.binding.step();
}

void renderScene(const panda::tools::Window& window, const panda::Engine& engine, panda::scene::Scene& scene)
{
    const auto extent = panda::expect(window.getFramebufferExtent(), "Read framebuffer extent");
    const auto aspect = static_cast<float>(extent.x) / static_cast<float>(extent.y);
    auto view = panda::expect(scene.createRenderView(aspect), "Create render view");
    const auto frame = panda::expect(engine.getWindowRenderer().beginFrame().and_then([&](auto&& scope) {
        return scope.render(view);
    }),
                                     "Render physics scene");
    panda::expect(frame.status == panda::FrameResult::Status::Suspended ? panda::tools::Window::waitForInput()
                                                                        : window.processInput(),
                  "Process window input");
}

void run(const panda::tools::Window& window, const panda::Engine& engine)
{
    const auto meshes = createMeshes(engine);
    auto demo = Demo {};
    setupDemo(demo, meshes);
    auto stopwatch = panda::tools::Stopwatch {};
    stopwatch.start();
    while (!window.shouldClose())
    {
        if (panda::expect(window.isMinimized(), "Check minimized state"))
        {
            panda::expect(panda::tools::Window::waitForInput(), "Wait while minimized");
            stopwatch.start();
            continue;
        }
        const auto elapsed = stopwatch.deltaSeconds();
        std::ignore = panda::expect(demo.accumulator.advance(elapsed,
                                                             [&demo] {
                                                                 return advanceOneStep(demo);
                                                             }),
                                    "Advance physics at a fixed rate");
        renderScene(window, engine, demo.scene);
    }
}
}

auto main() -> int
{
    try
    {
        std::ignore = panda::log::Logger::instance().addSink(std::make_unique<panda::log::StreamSink>(std::clog));
        const auto window =
            panda::expect(panda::tools::Window::create({1280, 720}, "Panda - Physics prototype"), "Create window");
        const auto engine = panda::expect(
            panda::Engine::createWithSurface(window,
                                             {.applicationName = "Panda physics prototype", .enableValidation = true}),
            "Create Engine");
        run(window, engine);
        return EXIT_SUCCESS;
    }
    catch (const std::exception& error)
    {
        panda::panic(error.what());
    }
}
