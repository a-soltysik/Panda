# External application

This is a standalone CMake application that adds the Panda checkout as a
subdirectory and links `Panda::Panda` for mesh creation, uploads and rendering.
It enables `Panda::Tools` only for its optional GLFW window helper. CUDA and
Scene are explicitly disabled; Import and Physics are not build targets.

Configure and build from the Panda checkout root:

```sh
cmake -S examples/application -B build-application
cmake --build build-application --parallel
```

The project locates Panda two directories above its source by default. To use a
separate Panda checkout, set `PANDA_SOURCE_TREE` to that checkout's path. The
example requires CMake 3.28 or later, a C++23 compiler, Vulkan 1.3 and a native
display. GLFW is fetched only because this application chooses the optional
window helper.

On Windows, run `build-application/app.exe` for a single-configuration
generator or `build-application/Release/app.exe` for a multi-configuration
generator. On Linux, run `build-application/app`.

The application creates a window before its Engine because the Engine borrows
the window surface. It creates CPU cube geometry, creates a GPU mesh, and writes
the geometry into an upload batch. `UploadBatch::write` snapshots the CPU bytes
into owned staging; the application waits for the submitted upload to complete
before rendering. The mesh handle remains alive across the loop, and each
`RenderView` owns a copy while Panda retains its GPU resources through frame
completion.

Each loop iteration reads the framebuffer extent, builds a perspective camera,
submits one lit mesh through `WindowRenderer::render`, and processes window
events. A zero-sized framebuffer waits for input until the window is restored.
On shutdown, local destruction releases the mesh and Engine before the window.
