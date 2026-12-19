#include <chrono>
#include <cstdlib>
#include <exception>
#include <glm/ext/matrix_transform.hpp>
#include <glm/ext/vector_uint2.hpp>
#include <glm/trigonometric.hpp>
#include <iostream>
#include <panda/Engine.hpp>
#include <panda/diagnostics/Assert.hpp>
#include <panda/geometry/Plane.hpp>
#include <panda/geometry/Sphere.hpp>
#include <panda/rendering/Camera.hpp>
#include <panda/rendering/OffscreenRenderer.hpp>
#include <panda/rendering/RenderView.hpp>
#include <panda/resources/Mesh.hpp>
#include <panda/resources/OffscreenTarget.hpp>
#include <panda/submission/UploadBatch.hpp>
#include <panda/tools/image/Writer.hpp>
#include <tuple>

namespace
{
constexpr auto targetExtent = glm::uvec2 {960, 640};

struct SceneMeshes
{
    panda::Mesh sphere;
    panda::Mesh plane;
};

auto createSceneMeshes(const panda::Engine& engine) -> SceneMeshes
{
    const auto sphereGeometry = panda::expect(panda::createSphereGeometry(), "Create sphere geometry");
    const auto planeGeometry = panda::createPlaneGeometry();
    auto meshes = SceneMeshes {
        .sphere =
            panda::expect(engine.getResourceManager().createMeshForGeometry(sphereGeometry), "Create sphere mesh"),
        .plane = panda::expect(engine.getResourceManager().createMeshForGeometry(planeGeometry), "Create plane mesh")};
    auto upload = engine.getSubmissionManager().createUploadBatch();
    panda::expect(upload.write(meshes.sphere, sphereGeometry), "Upload sphere geometry");
    panda::expect(upload.write(meshes.plane, planeGeometry), "Upload plane geometry");
    std::ignore = panda::expect(upload.submit(), "Submit geometry upload");
    return meshes;
}

auto createView(const SceneMeshes& meshes) -> panda::RenderView
{
    const auto camera =
        panda::expect(panda::createRenderCamera({
                          .position = {3.8F,                                              3.2F,  6.5F},
                          .target = {0.0F,                                              0.65F, 0.0F},
                          .up = {0.0F,                                              1.0F,  0.0F},
                          .aspectRatio = static_cast<float>(targetExtent.x) / static_cast<float>(targetExtent.y),
                          .lens = panda::PerspectiveLens {.verticalFieldOfViewRadians = glm::radians(42.0F),
                                       .nearPlane = 0.1F,
                                       .farPlane = 30.0F                                             }
    }),
                      "Create camera");
    const auto floor =
        glm::translate(glm::mat4 {1.0F}, {0.0F, -0.08F, 0.0F}) * glm::scale(glm::mat4 {1.0F}, {9.0F, 1.0F, 9.0F});
    auto spheres = panda::MeshDraw {.mesh = meshes.sphere, .shaderResources = {}};
    spheres.instances = {
        {.modelMatrix = glm::translate(glm::mat4 {1.0F}, {-1.6F, 0.5F, 0.0F}), .tint = {0.05F, 0.58F, 0.9F, 1.0F}},
        {.modelMatrix = glm::translate(glm::mat4 {1.0F}, {0.0F, 0.82F, 0.0F}) *
                        glm::scale(glm::mat4 {1.0F}, {1.64F, 1.64F, 1.64F}),
         .tint = {0.96F, 0.38F, 0.12F, 1.0F}},
        {.modelMatrix = glm::translate(glm::mat4 {1.0F}, {1.6F, 0.5F, 0.0F}), .tint = {0.3F, 0.78F, 0.38F, 1.0F}}
    };
    return {
        .camera = camera,
        .lights = {panda::DirectionalLight {.direction = {-0.45F, -0.85F, -0.42F},
                                            .settings = {.shadow = panda::ShadowSettings {}}}},
        .meshes = {{.mesh = meshes.plane,
                    .instances = {{.modelMatrix = floor, .tint = {0.76F, 0.79F, 0.84F, 1.0F}}},
                    .shaderResources = {}},
                   spheres},
        .environment = {},
        .skybox = {},
        .proceduralDraws = {}
    };
}

void writePoster(const panda::Engine& engine, const SceneMeshes& meshes)
{
    const auto target = panda::expect(engine.getResourceManager().createOffscreenTarget({.extent = targetExtent}),
                                      "Create offscreen target");
    const auto view = createView(meshes);
    const auto frame = panda::expect(engine.getOffscreenRenderer().beginFrame(target).and_then([&](auto&& scope) {
        return scope.render(view);
    }),
                                     "Render poster");
    const auto& submission = panda::expect(frame.submission, "Read rendered poster submission");
    auto readback = panda::expect(engine.getOffscreenRenderer().beginReadback(target, submission.completion),
                                  "Begin poster readback");
    const auto waited = panda::expect(
        engine.getSubmissionManager().waitCompletion(readback.getCompletionPoint(), std::chrono::seconds {10}),
        "Wait for poster readback");
    panda::expect(waited == panda::WaitStatus::Completed, "Poster readback did not complete");
    auto maybeImage = panda::expect(readback.tryRead(), "Read rendered poster");
    const auto& image = panda::expect(maybeImage, "Poster readback is not ready");
    panda::expect(panda::tools::image::writePng(image.getView(), "offscreen.png"), "Write offscreen.png");
    std::cout << "Wrote offscreen.png (" << image.extent.x << "x" << image.extent.y << ")\n";
}
}

auto main() -> int
{
    try
    {
        const auto engine = panda::expect(panda::Engine::create(), "Create Engine");
        const auto meshes = createSceneMeshes(engine);
        writePoster(engine, meshes);
        return EXIT_SUCCESS;
    }
    catch (const std::exception& error)
    {
        panda::panic(error.what());
    }
}
