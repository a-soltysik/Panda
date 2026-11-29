#include <chrono>
#include <cstdlib>
#include <exception>
#include <glm/ext/vector_uint2.hpp>
#include <glm/trigonometric.hpp>
#include <panda/Engine.hpp>
#include <panda/diagnostics/Assert.hpp>
#include <panda/geometry/Cube.hpp>
#include <panda/rendering/Camera.hpp>
#include <panda/rendering/RenderView.hpp>
#include <panda/resources/Mesh.hpp>
#include <panda/submission/SubmissionManager.hpp>
#include <panda/tools/gui/Window.hpp>

namespace
{
auto uploadCube(const panda::Engine& engine) -> panda::Mesh
{
    const auto geometry = panda::createCubeGeometry();
    auto mesh = panda::expect(engine.getResourceManager().createMeshFromGeometry(geometry), "Create the cube mesh");
    auto upload = panda::expect(engine.getSubmissionManager().createUploadBatch(), "Create the upload batch");
    panda::expect(upload.write(mesh, geometry), "Stage the cube geometry");
    const auto completion = panda::expect(upload.submit(), "Submit the cube upload");
    const auto status = panda::expect(engine.getSubmissionManager().wait(completion, std::chrono::seconds {10}),
                                      "Wait for the cube upload");
    panda::expect(status == panda::WaitStatus::Completed, "Cube upload did not finish in time");
    return mesh;
}

auto createView(const panda::Mesh& cube, glm::uvec2 extent) -> panda::RenderView
{
    auto cubeDraw = panda::MeshDraw {.mesh = cube};
    cubeDraw.material.baseColor = {0.35F, 0.55F, 0.85F, 1.0F};

    return {
        .camera = panda::expect(
            panda::createPerspectiveCamera({.position = {2.5F, 2.0F, 3.5F},
                                            .target = {},
                                            .up = {0.0F, 1.0F, 0.0F},
                                            .verticalFieldOfViewRadians = glm::radians(50.0F),
                                            .aspectRatio = static_cast<float>(extent.x) / static_cast<float>(extent.y),
                                            .nearPlane = 0.1F,
                                            .farPlane = 100.0F}
            ),
            "Create the camera"),
        .lights = {panda::DirectionalLight {.direction = {-0.2F, -1.0F, -0.15F}, .intensity = 1.5F}},
        .meshes = {cubeDraw},
    };
}

void run(const panda::tools::Window& window, const panda::Engine& engine, const panda::Mesh& cube)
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

        const auto view = createView(cube, extent);
        const auto frame = panda::expect(renderer.render(view), "Render the cube");
        panda::expect(frame.status == panda::FrameResult::Status::Suspended ? panda::tools::Window::waitForInput()
                                                                            : window.processInput(),
                      "Process window input");
    }
}
}

auto main() -> int
{
    try
    {
        const auto window =
            panda::expect(panda::tools::Window::create({1280, 720}, "Panda application"), "Create the window");
        const auto engine =
            panda::expect(panda::Engine::createWithSurface(window, {.applicationName = "Panda application"}),
                          "Create the Engine");
        const auto cube = uploadCube(engine);
        run(window, engine, cube);
        return EXIT_SUCCESS;
    }
    catch (const std::exception& error)
    {
        panda::panic(error.what());
    }
}
