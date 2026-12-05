#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <exception>
#include <glm/ext/quaternion_trigonometric.hpp>
#include <glm/ext/vector_float2.hpp>
#include <glm/ext/vector_uint2.hpp>
#include <glm/geometric.hpp>
#include <glm/gtc/packing.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/trigonometric.hpp>
#include <iostream>
#include <memory>
#include <panda/Engine.hpp>
#include <panda/diagnostics/Assert.hpp>
#include <panda/diagnostics/Logger.hpp>
#include <panda/geometry/Cube.hpp>
#include <panda/geometry/Geometry.hpp>
#include <panda/geometry/Plane.hpp>
#include <panda/geometry/Sphere.hpp>
#include <panda/math/Transform.hpp>
#include <panda/rendering/RenderView.hpp>
#include <panda/resources/Mesh.hpp>
#include <panda/resources/PixelFormat.hpp>
#include <panda/resources/Texture.hpp>
#include <panda/scene/Entity.hpp>
#include <panda/scene/Scene.hpp>
#include <panda/submission/CompletionPoint.hpp>
#include <panda/submission/UploadBatch.hpp>
#include <panda/tools/Stopwatch.hpp>
#include <panda/tools/gui/Window.hpp>
#include <span>
#include <tuple>
#include <utility>
#include <vector>

namespace
{
using HdrColor = std::array<float, 4>;
using PackedHdrColor = std::array<std::uint16_t, 4>;
using EnvironmentFaces = std::array<std::vector<std::uint16_t>, 6>;

constexpr auto environmentFaceSize = std::uint32_t {16};
constexpr auto environmentFaceCount = std::size_t {6};

constexpr auto diffuseIrradiance = HdrColor {1.0F, 1.0F, 1.0F, 1.0F};
constexpr auto sharpEnvironmentFaces = std::array {
    HdrColor {2.0F,  0.5F,  0.25F, 1.0F},
    HdrColor {0.25F, 0.5F,  2.0F,  1.0F},
    HdrColor {2.0F,  1.5F,  0.5F,  1.0F},
    HdrColor {0.5F,  0.25F, 0.25F, 1.0F},
    HdrColor {0.5F,  0.75F, 2.0F,  1.0F},
    HdrColor {2.0F,  0.25F, 1.5F,  1.0F}
};

auto packHdrColor(HdrColor color) -> PackedHdrColor
{
    auto packed = PackedHdrColor {};
    std::ranges::transform(color, packed.begin(), [](float channel) {
        return glm::packHalf1x16(channel);
    });
    return packed;
}

auto makeHdrFace(glm::uvec2 extent, HdrColor color) -> std::vector<std::uint16_t>
{
    auto pixels = std::vector<std::uint16_t>(static_cast<std::size_t>(extent.x) * extent.y * color.size());
    const auto packed = packHdrColor(color);
    for (auto offset = std::size_t {}; offset < pixels.size(); offset += color.size())
    {
        std::ranges::copy(packed, pixels.begin() + static_cast<std::ptrdiff_t>(offset));
    }
    return pixels;
}

auto makeMaterial(float metallic, float roughness) -> panda::Material
{
    auto material = panda::Material {};
    material.metallic = metallic;
    material.roughness = roughness;
    return material;
}

void addEnvironmentHighlight(EnvironmentFaces& sourceFaces)
{
    static constexpr auto highlightStart = 6U;
    static constexpr auto highlightExtent = 4U;
    const auto highlight = packHdrColor({8.0F, 6.0F, 4.0F, 1.0F});
    for (auto row = highlightStart; row < highlightStart + highlightExtent; ++row)
    {
        for (auto column = highlightStart; column < highlightStart + highlightExtent; ++column)
        {
            const auto offset =
                ((static_cast<std::size_t>(row) * environmentFaceSize) + column) * sharpEnvironmentFaces.at(4).size();
            std::ranges::copy(highlight, sourceFaces.at(4).begin() + static_cast<std::ptrdiff_t>(offset));
        }
    }
}

auto makeEnvironmentSourceFaces() -> EnvironmentFaces
{
    auto sourceFaces = EnvironmentFaces {};
    for (auto face = std::uint32_t {}; face < sourceFaces.size(); ++face)
    {
        sourceFaces.at(face) = makeHdrFace({environmentFaceSize, environmentFaceSize}, sharpEnvironmentFaces.at(face));
    }
    addEnvironmentHighlight(sourceFaces);
    return sourceFaces;
}

void uploadEnvironmentMaps(const panda::Engine& context,
                           const panda::Texture& diffuse,
                           const panda::Texture& specular,
                           const EnvironmentFaces& sourceFaces)
{
    auto upload = panda::expect(context.getSubmissionManager().createUploadBatch(), "Create environment upload batch");
    for (auto face = std::uint32_t {}; face < environmentFaceCount; ++face)
    {
        const auto diffusePixels = makeHdrFace({1, 1}, diffuseIrradiance);
        panda::expect(upload.write(diffuse,
                                   std::as_bytes(std::span {
                                       diffusePixels
        }),
                                   {.extent = {1, 1}, .arrayLayer = face}),
                      "Stage diffuse irradiance face");
        panda::expect(upload.write(specular,
                                   std::as_bytes(std::span {
                                       sourceFaces.at(face)
        }),
                                   {.extent = {environmentFaceSize, environmentFaceSize}, .arrayLayer = face}),
                      "Stage specular environment face");
    }
    const auto completion = panda::expect(upload.submit(), "Submit environment cubemaps");
    const auto status = panda::expect(context.getSubmissionManager().wait(completion, std::chrono::seconds {10}),
                                      "Wait for environment upload");
    panda::expect(status == panda::WaitStatus::Completed, "Environment upload did not finish in time");
}

auto createEnvironment(const panda::Engine& context) -> panda::EnvironmentLighting
{
    const auto sourceFaces = makeEnvironmentSourceFaces();
    auto diffuse = panda::expect(context.getResourceManager().createTexture({
                                     .extent = {1, 1},
                                     .format = panda::PixelFormat::Rgba16Float,
                                     .usage = panda::TextureUsage::TransferDestination | panda::TextureUsage::Sampled,
                                     .type = panda::TextureType::CubeMap
    }),
                                 "Create diffuse irradiance cubemap");
    auto specular = panda::expect(context.getResourceManager().createTexture({
                                      .extent = {environmentFaceSize, environmentFaceSize},
                                      .format = panda::PixelFormat::Rgba16Float,
                                      .usage = panda::TextureUsage::TransferDestination | panda::TextureUsage::Sampled,
                                      .mipPolicy = panda::TextureMipPolicy::GenerateSpecularEnvironment,
                                      .specularEnvironmentSamplesPerTexel = 128,
                                      .type = panda::TextureType::CubeMap
    }),
                                  "Create prefiltered specular cubemap");
    uploadEnvironmentMaps(context, diffuse, specular, sourceFaces);
    return {.diffuseIrradiance = std::move(diffuse), .specularRadiance = std::move(specular)};
}

struct AnimatedObjects
{
    panda::scene::Entity group;
    std::vector<panda::scene::Entity> objects;
};

struct SceneDemoState
{
    const panda::tools::Window& window;
    const panda::Engine& engine;
    panda::scene::Scene& scene;
    const AnimatedObjects& animatedObjects;
};

struct SceneMeshes
{
    panda::Mesh cube;
    panda::Mesh ground;
    panda::Mesh sphere;
    panda::Mesh triangle;
};

auto createTriangleGeometry() -> panda::Geometry
{
    auto geometry = panda::Geometry {};
    geometry.vertices = {
        {.position = {-0.7F, 0.0F, 0.0F}, .normal = {0.0F, 0.0F, 1.0F}, .color = {1.0F, 0.2F, 0.1F, 1.0F}},
        {.position = {0.7F, 0.0F, 0.0F},  .normal = {0.0F, 0.0F, 1.0F}, .color = {0.1F, 1.0F, 0.2F, 1.0F}},
        {.position = {0.0F, 1.4F, 0.0F},  .normal = {0.0F, 0.0F, 1.0F}, .color = {0.2F, 0.3F, 1.0F, 1.0F}}
    };
    return geometry;
}

auto addTriangle(panda::scene::Scene& scene, const panda::Mesh& triangle, glm::vec2 grid) -> panda::scene::Entity
{
    const auto object = panda::expect(
        scene.createEntity({
            .name = "Vertex-colored triangle",
            .transform = {.position = {2.0F * grid.x, 0.0F, 2.0F * grid.y},
                          .rotation = glm::angleAxis(glm::radians(30.0F), glm::vec3 {0.0F, 1.0F, 0.0F})}
    }),
        "Create triangle object");
    panda::expect(scene.setMesh(object, panda::scene::MeshInstance {.mesh = triangle}), "Attach triangle mesh");
    return object;
}

void addCamera(panda::scene::Scene& scene)
{
    static constexpr auto position = glm::vec3 {7.0F, 5.0F, 9.0F};
    const auto camera = panda::expect(
        scene.createEntity({
            .name = "Camera",
            .transform = {.position = position,
                          .rotation = glm::quatLookAtRH(glm::normalize(-position), glm::vec3 {0.0F, 1.0F, 0.0F})}
    }),
        "Create camera object");
    panda::expect(
        scene.setCamera(camera, panda::scene::PerspectiveCamera {.verticalFieldOfViewRadians = glm::radians(50.0F)}),
        "Attach camera lens");
    panda::expect(scene.setActiveCamera(camera), "Select camera");
}

void addDirectionalLights(panda::scene::Scene& scene)
{
    const auto light = panda::expect(
        scene.createEntity({.name = "Sun",
                            .transform = {.rotation = glm::quatLookAtRH(glm::normalize(glm::vec3 {0.55F, -0.6F, 0.58F}),
                                                                        glm::vec3 {0.0F, 1.0F, 0.0F})}}),
        "Create light object");
    panda::expect(scene.setLight(light, panda::scene::DirectionalLight {.shadow = panda::ShadowSettings {}}),
                  "Attach directional light");
    const auto fillLight = panda::expect(
        scene.createEntity(
            {.name = "Unshadowed fill",
             .transform = {.rotation = glm::quatLookAtRH(glm::normalize(glm::vec3 {-0.65F, -0.45F, -0.3F}),
                                                         glm::vec3 {0.0F, 1.0F, 0.0F})}}),
        "Create fill light");
    panda::expect(scene.setLight(fillLight, panda::scene::DirectionalLight {.intensity = 0.25F, .shadow = {}}),
                  "Attach fill light");
}

void addPointLight(panda::scene::Scene& scene)
{
    const auto pointLight =
        panda::expect(scene.createEntity({.name = "Blue point light", .transform = {.position = {-3.0F, 1.5F, 0.0F}}}),
                      "Create point light");
    panda::expect(scene.setLight(pointLight,
                                 panda::scene::PointLight {
                                     .color = {0.25F, 0.45F, 1.0F},
                                     .intensity = 18.0F,
                                     .range = 6.0F,
                                     .shadow = panda::ShadowSettings {}
    }),
                  "Attach point light");
}

void addSpotLight(panda::scene::Scene& scene)
{
    static constexpr auto spotPosition = glm::vec3 {3.0F, 5.0F, 2.0F};
    const auto spotDirection = glm::normalize(-spotPosition);
    const auto spotLight =
        panda::expect(scene.createEntity({
                          .name = "Warm spot light",
                          .transform = {.position = spotPosition,
                                        .rotation = glm::quatLookAtRH(spotDirection, glm::vec3 {0.0F, 1.0F, 0.0F})}
    }),
                      "Create spot light");
    panda::expect(scene.setLight(spotLight,
                                 panda::scene::SpotLight {
                                     .color = {1.0F, 0.68F, 0.35F},
                                     .intensity = 32.0F,
                                     .range = 9.0F,
                                     .innerConeAngleRadians = glm::radians(15.0F),
                                     .outerConeAngleRadians = glm::radians(25.0F),
                                     .shadow = panda::ShadowSettings {}
    }),
                  "Attach spot light");
}

void addGround(panda::scene::Scene& scene, const panda::Mesh& ground, panda::scene::MaterialId materialId)
{
    const auto floor =
        panda::expect(scene.createEntity({
                          .name = "Ground",
                          .transform = {.position = {0.0F, -0.5F, 0.0F}, .scale = {14.0F, 1.0F, 14.0F}}
    }),
                      "Create ground object");
    panda::expect(scene.setMesh(floor,
                                panda::scene::MeshInstance {
                                    .mesh = ground,
                                    .tint = {0.45F, 0.47F, 0.5F, 1.0F},
                                    .materialId = materialId
    }),
                  "Attach ground");
}

auto addSphere(panda::scene::Scene& scene,
               const panda::Mesh& sphere,
               const panda::scene::Entity& group,
               panda::scene::MaterialId materialId) -> panda::scene::Entity
{
    const auto object = panda::expect(scene.createEntity({.name = "Sphere", .transform = {.scale = glm::vec3 {1.3F}}}),
                                      "Create sphere object");
    panda::expect(scene.setMesh(object,
                                panda::scene::MeshInstance {
                                    .mesh = sphere,
                                    .tint = {0.95F, 0.95F, 0.95F, 1.0F},
                                    .materialId = materialId
    }),
                  "Attach sphere mesh");
    panda::expect(scene.setParent(object, group), "Parent sphere to group");
    return object;
}

auto addCube(panda::scene::Scene& scene,
             panda::scene::MeshInstance mesh,
             const panda::scene::Entity& group,
             glm::vec2 grid) -> panda::scene::Entity
{
    const auto object = panda::expect(
        scene.createEntity({
            .name = "Cube",
            .transform = {.position = {2.0F * grid.x, 0.0F, 2.0F * grid.y},
                          .rotation = glm::angleAxis(glm::radians(30.0F), glm::vec3 {0.0F, 1.0F, 0.0F})}
    }),
        "Create cube object");
    mesh.tint = glm::vec4 {0.5F + (0.25F * grid.x), 0.5F + (0.25F * grid.y), 0.7F, 1.0F};
    panda::expect(scene.setMesh(object, std::move(mesh)), "Attach shared cube mesh");
    panda::expect(scene.setParent(object, group), "Parent cube to group");
    return object;
}

void addGridObjects(panda::scene::Scene& scene,
                    const SceneMeshes& meshes,
                    AnimatedObjects& objects,
                    panda::scene::MaterialId materialId)
{
    static constexpr auto gridRadius = 1;
    static constexpr auto gridSide = (gridRadius * 2) + 1;
    static constexpr auto centerIndex = (gridSide * gridSide) / 2;
    static constexpr auto triangleIndex = (gridSide * gridSide) - 1;
    for (auto index = 0; index < gridSide * gridSide; ++index)
    {
        const auto column = (index / gridSide) - gridRadius;
        const auto row = (index % gridSide) - gridRadius;
        if (index == centerIndex)
        {
            objects.objects.push_back(addSphere(scene, meshes.sphere, objects.group, materialId));
        }
        else if (index == triangleIndex)
        {
            objects.objects.push_back(
                addTriangle(scene, meshes.triangle, glm::vec2 {static_cast<float>(column), static_cast<float>(row)}));
        }
        else
        {
            objects.objects.push_back(addCube(scene,
                                              {.mesh = meshes.cube, .materialId = materialId},
                                              objects.group,
                                              glm::vec2 {static_cast<float>(column), static_cast<float>(row)}));
        }
    }
}

auto addObjects(panda::scene::Scene& scene, const SceneMeshes& meshes) -> AnimatedObjects
{
    const auto materialId = panda::expect(scene.registerMaterial(makeMaterial(0.7F, 0.3F)), "Register grid material");
    addGround(scene, meshes.ground, materialId);
    auto objects =
        AnimatedObjects {.group = panda::expect(scene.createEntity({.name = "Animated group"}), "Create group"),
                         .objects = {}};
    addGridObjects(scene, meshes, objects, materialId);
    return objects;
}

void animateGroup(panda::scene::Scene& scene, const panda::scene::Entity& group, float elapsed)
{
    static constexpr auto angularSpeed = 0.3F;
    panda::expect(
        scene.setLocalTransform(group,
                                {.rotation = glm::angleAxis(angularSpeed * elapsed, glm::vec3 {0.0F, 1.0F, 0.0F})}),
        "Rotate group");
}

void animateWave(panda::scene::Scene& scene, std::span<const panda::scene::Entity> objects, float elapsed)
{
    static constexpr auto amplitude = 0.8F;
    static constexpr auto angularSpeed = 2.0F;
    for (const auto& object : objects)
    {
        auto transform = panda::expect(scene.getLocalTransform(object), "Read object transform");
        const auto radius = glm::length(glm::vec2 {transform.position.x, transform.position.z});
        transform.position.y = amplitude * (1.0F + glm::sin((angularSpeed * elapsed) - radius));
        panda::expect(scene.setLocalTransform(object, transform), "Animate object wave");
    }
}

void drawLoop(const SceneDemoState& demo)
{
    auto stopwatch = panda::tools::Stopwatch {};
    stopwatch.start();
    const auto& renderer = demo.engine.getWindowRenderer();
    while (!demo.window.shouldClose())
    {
        if (panda::expect(demo.window.isMinimized(), "Check whether the window is minimized"))
        {
            panda::expect(panda::tools::Window::waitForInput(), "Wait while framebuffer is suspended");
            continue;
        }
        const auto extent = panda::expect(demo.window.getFramebufferExtent(), "Read framebuffer size");
        const auto elapsed = stopwatch.elapsedSeconds();
        animateGroup(demo.scene, demo.animatedObjects.group, elapsed);
        animateWave(demo.scene, demo.animatedObjects.objects, elapsed);
        const auto aspect = static_cast<float>(extent.x) / static_cast<float>(extent.y);
        auto view = panda::expect(demo.scene.createRenderView(aspect), "Prepare scene");
        const auto frame = panda::expect(renderer.beginFrame().and_then([&](auto&& frameScope) {
            return frameScope.render(view);
        }),
                                         "Render scene");
        panda::expect(frame.status == panda::FrameResult::Status::Suspended ? panda::tools::Window::waitForInput()
                                                                            : demo.window.processInput(),
                      "Process input");
    }
}

auto createMeshes(const panda::Engine& context) -> SceneMeshes
{
    const auto cubeGeometry = panda::createCubeGeometry();
    const auto groundGeometry = panda::createPlaneGeometry();
    const auto sphereGeometry =
        panda::expect(panda::createSphereGeometry({.longitudeSegments = 48, .latitudeRings = 24}),
                      "Create sphere geometry");
    const auto triangleGeometry = createTriangleGeometry();
    const auto meshes = SceneMeshes {
        .cube = panda::expect(context.getResourceManager().createMeshFromGeometry(cubeGeometry), "Create cube mesh"),
        .ground =
            panda::expect(context.getResourceManager().createMeshFromGeometry(groundGeometry), "Create ground mesh"),
        .sphere =
            panda::expect(context.getResourceManager().createMeshFromGeometry(sphereGeometry), "Create sphere mesh"),
        .triangle = panda::expect(context.getResourceManager().createMeshFromGeometry(triangleGeometry),
                                  "Create triangle mesh")};
    auto batch = panda::expect(context.getSubmissionManager().createUploadBatch(), "Create upload batch");
    panda::expect(batch.write(meshes.cube, cubeGeometry), "Stage cube");
    panda::expect(batch.write(meshes.ground, groundGeometry), "Stage ground");
    panda::expect(batch.write(meshes.sphere, sphereGeometry), "Stage sphere");
    panda::expect(batch.write(meshes.triangle, triangleGeometry), "Stage triangle");
    const auto completion = panda::expect(batch.submit(), "Submit geometry upload");
    const auto status = panda::expect(context.getSubmissionManager().wait(completion, std::chrono::seconds {10}),
                                      "Wait for geometry upload");
    panda::expect(status == panda::WaitStatus::Completed, "Geometry upload did not finish in time");
    return meshes;
}

void run(const panda::tools::Window& window, const panda::Engine& context)
{
    const auto meshes = createMeshes(context);
    auto scene = panda::scene::Scene {};
    addCamera(scene);
    addDirectionalLights(scene);
    addPointLight(scene);
    addSpotLight(scene);
    const auto objects = addObjects(scene, meshes);
    const auto environment = createEnvironment(context);
    scene.setEnvironment(environment);
    scene.setSkybox(environment.specularRadiance);
    drawLoop({.window = window, .engine = context, .scene = scene, .animatedObjects = objects});
}
}

auto main() -> int
{
    try
    {
        std::ignore = panda::log::Logger::instance().addSink(std::make_unique<panda::log::StreamSink>(std::clog));
        const auto window =
            panda::expect(panda::tools::Window::create(glm::uvec2 {1280, 720}, "Panda - Scene demo"), "Create window");
        auto context = panda::expect(
            panda::Engine::createWithSurface(window, {.applicationName = "Panda scene demo", .enableValidation = true}),
            "Create Vulkan context");
        run(window, context);
        return EXIT_SUCCESS;
    }
    catch (const std::exception& error)
    {
        panda::panic(error.what());
    }
}
