# Use cases and implementation flows

These documents connect application goals with Panda's implementation. Groups
distinguish application workflows from shared subflows. Read the positive path
first, then follow the variants table to failures and cleanup. Class and method
names identify main participants; diagrams omit incidental forwarding and helper
calculations.

## Engine and window lifecycle

### Application goals

| Flow                                                                                 | Boundary                                                                                     |
|--------------------------------------------------------------------------------------|----------------------------------------------------------------------------------------------|
| [UC Create an Engine](create-context.md)                                             | Headless or windowed initialization, ownership and partial-failure cleanup                   |
| [UC Configure and receive application/backend diagnostics](configure-diagnostics.md) | Register log sinks, filter entries and receive Vulkan validation messages                    |
| [UC Shut down an Engine safely](shutdown-context.md)                                 | Release caller-owned handles, drain internal work and tear down Engine services              |
| [UC Create and release a native window](create-window.md)                            | Optional Panda::Tools/GLFW wrapper; applications may provide their own `WindowSurface`       |
| [UC Run a window event loop](run-window-event-loop.md)                               | Process input and close requests; poll while active and wait while presentation is suspended |

### Shared subflows

| Flow                                                            | Parent or callers                                                                               |
|-----------------------------------------------------------------|-------------------------------------------------------------------------------------------------|
| [UC Select a compatible Vulkan device](select-vulkan-device.md) | Device capability and queue-family selection called by [UC Create an Engine](create-context.md) |

## Resource creation and memory

### Application goals

| Flow                                                           | Boundary                                                                          |
|----------------------------------------------------------------|-----------------------------------------------------------------------------------|
| [UC Create a buffer](create-buffer.md)                         | Worked example: ordinary buffer creation, ownership and binding-failure cleanup   |
| [UC Create a texture and its default view](create-texture.md)  | Validate, allocate, bind and publish a 2D image or cubemap with its internal view |
| [UC Create mesh storage with optional indices](create-mesh.md) | Derive sizes and publish vertex/optional index buffers only when all succeed      |

### Shared subflows

| Flow                                                                     | Parent or callers                                               |
|--------------------------------------------------------------------------|-----------------------------------------------------------------|
| [UC Allocate a compatible device-memory range](allocate-memory-range.md) | Resource and staging-buffer creators                            |
| [UC Return a resource memory range](release-memory-range.md)             | Final owners of buffers, textures, meshes and staging resources |

## Uploads and completion

### Application goals

| Flow                                                                     | Boundary                                                                    |
|--------------------------------------------------------------------------|-----------------------------------------------------------------------------|
| [UC Upload bytes into a buffer](upload-buffer.md)                        | Snapshot, ordered buffer writes, asynchronous submission and retry behavior |
| [UC Upload texture contents or regions](upload-texture.md)               | Upload 2D regions, mip levels or cubemap faces through one batch            |
| [UC Upload a complete mesh payload into a batch](upload-mesh-payload.md) | Stage vertex and optional index data before appending either write          |
| [UC Observe or wait for submitted GPU work](observe-completion.md)       | Engine-scoped completion queries and bounded waits                          |

### Shared subflows

| Flow                                                                             | Parent or callers                                                             |
|----------------------------------------------------------------------------------|-------------------------------------------------------------------------------|
| [UC Snapshot caller bytes into batch-owned staging](snapshot-upload-staging.md)  | Buffer, texture and mesh upload operations                                    |
| [UC Commit work to the Engine submission timeline](commit-context-submission.md) | Upload and rendering submissions                                              |
| [UC Reclaim completed upload packets](reclaim-completed-uploads.md)              | Upload staging, resource creation, completion observation and Engine shutdown |

## Compute and shared buffers

### Application goals

| Flow                                                                                    | Boundary                                                                                            |
|-----------------------------------------------------------------------------------------|-----------------------------------------------------------------------------------------------------|
| [UC Create and import an external buffer](create-external-buffer.md)                    | Optional CUDA availability check, dedicated Vulkan allocation and CUDA import; ends before GPU work |
| [UC Alternate Vulkan and CUDA work on a shared buffer](alternate-shared-buffer-work.md) | Upload initial state, hand it to CUDA, then read the result in camera and shadow shaders            |
| [UC Submit Vulkan compute before rendering](submit-compute-work.md)                     | Record application-selected dispatches before camera and shadow shader reads                        |

## Scene and application workflows

### Application goals

| Flow                                                                      | Boundary                                                                                             |
|---------------------------------------------------------------------------|------------------------------------------------------------------------------------------------------|
| [UC Use the interactive model viewer](application-model-viewer.md)        | Edit a Scene from opt-in ImGui panels, import models, add lights and draw transient debug markers    |
| [UC Prepare a render view from scene objects](render-scene-transforms.md) | Collect visible meshes, active camera, lights, scene environment and skybox into a renderer snapshot |
| [UC Save and load a scene document](save-load-scene-document.md)          | Export editable state and asset references, prepare runtime assets and reconstruct a new Scene       |
| [UC Step a CPU physics world](step-physics-world.md)                      | Advance fixed simulation steps, solve explicit collider contacts and synchronize Scene poses         |

## Rendering, presentation and readback

### Application goals

| Flow                                                                        | Boundary                                                                                         |
|-----------------------------------------------------------------------------|--------------------------------------------------------------------------------------------------|
| [UC Render and present an application view](render-view.md)                 | Validate draws, retain shader resources and present with frame/image synchronization             |
| [UC Render a view to an image](render-offscreen-view.md)                    | Submit a view to a target and optionally copy its pixels to host memory                          |
| [UC Suspend presentation and recreate the swapchain](recreate-swapchain.md) | Handle framebuffer changes, minimized windows and failed swapchain replacement                   |
| [UC Write an image file](write-image-file.md)                               | Validate an `ImageReadback` and write raw RGBA, PNG, BMP or JPEG through optional `Panda::Tools` |

### Shared subflows

| Flow                                                                                           | Parent or callers                                             |
|------------------------------------------------------------------------------------------------|---------------------------------------------------------------|
| [UC Render a view through the shared HDR path](render-hdr-output.md)                           | Window and offscreen rendering                                |
| [UC Retire an acquired image after frame work fails](retire-acquired-image.md)                 | Frame recording or submission failure after image acquisition |
| [UC Recover from a presentation failure after GPU submission](recover-presentation-failure.md) | Presentation failure after accepted GPU work                  |
| [UC Drain frame and presentation use](drain-presentation.md)                                   | Swapchain replacement and Engine shutdown                     |

## Shader workflows

### Application goals

| Flow                                                            | Boundary                                                                      |
|-----------------------------------------------------------------|-------------------------------------------------------------------------------|
| [UC Create a graphics shader program](create-shader-program.md) | Validate and retain camera and shadow SPIR-V for one Engine                   |
| [UC Reload a graphics shader program](reload-shader-program.md) | Publish an ABI-compatible revision and prepare its pipelines before rendering |

## Measurement and benchmarking

### Application goals

| Flow                                                                                    | Boundary                                                                              |
|-----------------------------------------------------------------------------------------|---------------------------------------------------------------------------------------|
| [UC Collect paired CPU and GPU frame timings](collect-frame-timings.md)                 | Opt-in timestamp collection, CPU/GPU pairing and nonblocking sample retrieval         |
| [UC Execute a controlled benchmark smoke run and save a report](benchmark-smoke-run.md) | Validate a stable static-cube run, collect measured samples and write JSON/log output |

For authors, see the [conventions](../development/functional-documentation.md) and
[scenario template](template.md). The template is an authoring aid, not an
implemented feature. Shared guarantees remain in the
[resource contract](../design/contracts/resources.md) and other design contracts
listed in the [documentation index](../README.md).
