# Package and toolchain contract

Panda is a source package with static CMake libraries. Its public headers and
target-selection rules are listed here. The package does not provide an install or
export workflow, a binary SDK or a stable binary ABI.

## Source package first

Panda can be added with ordinary `add_subdirectory` or CPM. Static Panda libraries
do not imply static linking of every OS, driver or dependency library.

| Target                | Public headers                                                                                    | Selection and conditions                                                                  |
|-----------------------|---------------------------------------------------------------------------------------------------|-------------------------------------------------------------------------------------------|
| `Panda::Base`         | `panda/Error.hpp`, `panda/Stopwatch.hpp`, `panda/StrongAlias.hpp` and diagnostics headers         | Always available; independent of Engine and Physics                                       |
| `Panda::Core`         | Engine, geometry, math and rendering headers under `panda/`; include the specific headers you use | `PANDA_BUILD_ENGINE=ON` (default); requires Vulkan 1.3 development files and shader tools |
| `Panda::Scene`        | `panda/scene/Scene.hpp` and related scene headers                                                 | `PANDA_BUILD_SCENE=ON`; requires `PANDA_BUILD_ENGINE=ON`                                  |
| `Panda::Import`       | `panda/import/Import.hpp`                                                                         | `PANDA_BUILD_IMPORT=ON`; requires Scene                                                   |
| `Panda::SceneIO`      | `panda/scene/io/SceneFile.hpp`                                                                    | `PANDA_BUILD_SCENE_IO=ON`; requires Import and Scene                                      |
| `Panda::Tools`        | `panda/tools/camera/Navigation.hpp`, `panda/tools/debug/Draw.hpp`, `panda/tools/image/Writer.hpp` | `PANDA_BUILD_TOOLS=ON`; platform-neutral, requires Engine                                 |
| `Panda::Window`       | `panda/window/Window.hpp`                                                                         | `PANDA_BUILD_WINDOW=ON`; requires Engine and GLFW                                         |
| `Panda::Cuda`         | `panda/cuda/Cuda.hpp`, `Session.hpp`, `SharedBuffer.hpp`                                          | `PANDA_BUILD_CUDA=ON`; requires Engine and the CUDA Toolkit                               |
| `Panda::Physics`      | `panda/physics/World.hpp`                                                                         | `PANDA_BUILD_PHYSICS=ON`; CPU-only and configures without Engine, Vulkan or CUDA          |
| `Panda::PhysicsScene` | `panda/physics/scene/SceneBinding.hpp`                                                            | Available when Physics and Scene are enabled; there is no separate selection option       |
| `Panda::All`          | No umbrella header; CMake interface target                                                        | Available in a normal source build; links only production targets already enabled         |

Module headers live under `include/<module>/panda` and are exposed by their
corresponding target. Base is public and remains available without Engine or
Physics. Geometry and math are part of Core; there is no separate Geometry target
or build switch.

Scene provides runtime handles, scene-lifetime object IDs, names, TRS hierarchy,
cached world matrices, perspective and orthographic cameras, directional lights,
and render-view snapshots. The C++ scene API lives in `panda::scene`, including
`Scene`, `Entity`, `ObjectId` and `MeshComponent`. Core provides
`panda::rendering::DrawInstance`, `PerspectiveLens`, `OrthographicLens` and shared
`DirectionalLightSettings`, `PointLightSettings` and `SpotLightSettings`.
Optional Import and SceneIO provide model import and portable scene files.
Physics provides the CPU simulation module; `Panda::PhysicsScene` binds it to
Scene when both targets are enabled.
Shared resources, rendering types and math live in `panda::resources`,
`panda::rendering` and `panda::math`.
Engine defaults to ON. Core owns mesh data, CPU math, primitive generators and
the monotonic `panda::Stopwatch`; there is no separate Geometry target or build
switch. Base provides common errors, diagnostics and timing without requiring Core.
Core publicly depends on Base, so consumers linking Core receive it transitively.
With `PANDA_BUILD_ENGINE=OFF`,
the Core APIs and GLM are omitted, along with Vulkan, GLFW, shader tools and CUDA
discovery unless another selected module needs them. Disabled add-ons expose no
usable public target and trigger no discovery of their exclusive dependencies.
Scene, Tools, Window and CUDA publicly depend on Core. Dear ImGui is a Core
dependency; `EngineOptions::enableImGui` opts into its context and rendering
overlay. Window input stays behind the `WindowSurface` hooks, and Core does not
depend on GLFW. `Panda::Tools` provides scene-independent camera, debug-draw and
image-writing utilities; it does not provide the window wrapper. `Panda::Window`
is the optional static GLFW wrapper and is usable without Scene or Tools. The
`Panda::WindowGuiBackend` alias is an implementation dependency linked privately
by `Panda::Window`; consumers link `Panda::Window`.

`Panda::Cuda` provides device matching, external-buffer import and timeline
handoff. Its engine-facing API uses C++23 while a private C++20 Runtime adapter
isolates CUDA headers and native types. See the [compute contract](contracts/compute.md)
for the supported handoff and its device requirements. `Panda::All` does not
enable modules or discover dependencies; applications can later replace it with
specific targets whose transitive requirements provide lower-level libraries.
Production libraries follow module responsibilities, not unit-test boundaries.
Tests can supply mock object files for individual implementations while linking
the same module archives as applications;
see [controlled dependencies](../development/testing.md#controlled-dependencies).

Keep module headers under `include/<module>/panda` and implementations under
`src/<module>`, plus `shaders/` and `cmake/`. Base headers live under
`include/base/panda` and are implemented in `src/base`; `Panda::Base` exposes
common values and diagnostics. Core headers live under `include/core/panda` and
are grouped by namespaces such as `panda::geometry`, `panda::math`,
`panda::resources`, `panda::rendering`, `panda::submission`, `panda::interop` and
`panda::vulkan`. Core owns mesh payload, vertex-layout, primitive-generator and
math headers, with implementations under `src/core` and `src/core/geometry`.
`Panda::Core` is the target for these features.
`panda/Error.hpp`
has no Vulkan dependency, while `panda/vulkan/Error.hpp` owns Vulkan error conversion.
Compiled targets are linked once through the normal target graph; Core and add-ons
do not embed their objects.
`.agents/` is maintenance infrastructure, not part of the runtime package.

## Build configuration

The module options in the target table are the supported selection switches.
`PANDA_BUILD_ENGINE` defaults to ON; all other module options default to OFF.
Physics can be selected without Engine. Geometry and math are part of Core and
have no separate switches. Common package-level options include:

- `PANDA_BUILD_EXAMPLES`, `PANDA_BUILD_TESTS`, `PANDA_BUILD_BENCHMARKS`,
  `PANDA_BUILD_DOCS` and `PANDA_BUILD_DOC_CHECKS`.
- `PANDA_ENABLE_SHADER_RELOAD`, `PANDA_ENABLE_STACKTRACE` and `PANDA_ENABLE_UNITY`.

Coverage, sanitizers and static-analysis switches are documented in the
[quality policy](../development/quality.md).

`PANDA_BUILD_EXAMPLES=ON` enables Engine, Tools, Window, Scene, Physics, Import and
SceneIO. It does not enable CUDA or benchmarks. With CUDA left off, the compute
example contains its Vulkan backend only. `PANDA_BUILD_BENCHMARKS=ON` enables
Window but requires Tools and Engine; it does not enable Tools automatically.
`PANDA_BUILD_TESTS=ON` adds tests for selected targets without enabling modules.
Test presets select their own modules explicitly. `PANDA_BUILD_CUDA` remains
explicit, so a CPU-only configuration does not discover the CUDA Toolkit.

`PANDA_BUILD_DOC_CHECKS` adds the functional-documentation syntax target.
The `docs-checks` preset sets `PANDA_DOCS_ONLY` to configure that tooling without
a C++ compiler or engine dependencies. Node.js/npm are required only for these
checks; their parser packages are pinned and installed in the build directory. See
[functional documentation](../development/functional-documentation.md#maintenance-and-review)
for local commands and check scope.

`PANDA_BUILD_DOCS=ON` adds the `panda_docs` Doxygen target. It documents the public
header sets from enabled targets listed in `docs/api/CMakeLists.txt`; the
`gcc-docs` preset builds Base, Core and Scene headers. HTML is written to
`<build-dir>/docs/api/generated/html/`. The Quality workflow uploads that directory
as the [`panda-api-docs` artifact](../../.github/workflows/quality.yml). Generated
HTML is build output and does not belong in the source tree. API documentation and
functional-documentation checks are separate targets.

Warnings-as-errors, clang-tidy, cppcheck and clang-format checks are independently
selectable. They default to ON for top-level Panda development and OFF when Panda
is included by an application. The quality build enables all four.
`PANDA_SEPARATE_STATIC_ANALYSIS` moves C++ analysis from compilation to the explicit
`panda_static_analysis` target, using the exported compilation database. CI quality
presets enable this mode; local quality presets retain integrated analysis. An example
requested with a disabled required module fails configuration clearly.

CTest labels select execution levels independently of which suites are built. The
[test guide](../development/testing.md) owns test commands and preset definitions;
the [benchmark guide](../development/benchmarking.md) owns benchmark use.

For `add_subdirectory`, place a Panda source checkout next to the consumer and add
it before linking the application. Omit `PANDA_BUILD_WINDOW` and `Panda::Window`
for a Core-only consumer. The window target uses the public `Panda::Window` API;
GLFW and `Panda::WindowGuiBackend` remain private dependencies.

```cmake
set(PANDA_BUILD_ENGINE ON)
set(PANDA_BUILD_TOOLS OFF)
set(PANDA_BUILD_WINDOW ON)
set(PANDA_BUILD_CUDA OFF)
set(PANDA_BUILD_SCENE OFF)
set(PANDA_BUILD_PHYSICS OFF)
set(PANDA_BUILD_IMPORT OFF)
set(PANDA_BUILD_SCENE_IO OFF)

add_subdirectory("../Panda" panda)
add_executable(my_application main.cpp)
target_link_libraries(my_application PRIVATE Panda::Core Panda::Window)
```

With CPM.cmake already included, the same source package can be added at an
immutable revision. This example uses a full commit ID for repeatable checkout;
review a different full commit ID before updating it.

```cmake
CPMAddPackage(
        NAME Panda
        GITHUB_REPOSITORY a-soltysik/Panda
        GIT_TAG b1aad6fcdf85c5d64c621a5f0760e933fcdff17e
        OPTIONS
        "PANDA_BUILD_ENGINE ON"
        "PANDA_BUILD_TOOLS OFF"
        "PANDA_BUILD_WINDOW ON"
        "PANDA_BUILD_CUDA OFF"
        "PANDA_BUILD_SCENE OFF"
        "PANDA_BUILD_PHYSICS OFF"
        "PANDA_BUILD_IMPORT OFF"
        "PANDA_BUILD_SCENE_IO OFF"
)
add_executable(my_application main.cpp)
target_link_libraries(my_application PRIVATE Panda::Core Panda::Window)
```

The [direct rendering example](../../examples/simple_scene/README.md) shows the
public rendering calls without CUDA or Scene. For wider application integration,
the [application example](../../examples/application/README.md) demonstrates
Scene, Import and SceneIO.

`Panda::Core` supplies the engine, mesh contract, transforms, projections and
shape generators. Common error and diagnostic support arrives through the internal
Base dependency. Tests may stay enabled with Engine disabled to exercise the
independent Base support.

```cpp
#include <panda/Error.hpp>
#include <panda/diagnostics/log/Logger.hpp>

const auto error = panda::makeError(panda::ErrorCode::InvalidArgument, "bad input");
panda::log::error("{}", error.message);
```

```cpp
#include <panda/geometry/Cube.hpp>
#include <panda/math/Projection.hpp>
#include <panda/math/Transform.hpp>

const auto cube = panda::geometry::createCubeGeometry();
const auto model = panda::math::createModelMatrix({});
const auto projection = panda::math::createPerspectiveProjection(1.0F, 16.0F / 9.0F, 0.1F, 100.0F);
```

Use target-scoped language requirements, warnings, and definitions. Do not force
global `CMAKE_CXX_STANDARD`, `BUILD_SHARED_LIBS`, exception flags, dependency test
settings, or consumer warnings. MSAA, anisotropy, and benchmark durations remain
runtime settings, not CMake switches. No source copying or application-specific
changes to Panda are required for a consumer.

Owned C++ targets compiled by MSVC use `/bigobj` to accommodate template-generated
COFF sections. This is a private build option shared by libraries, examples and
tests; it is not propagated to consumers, dependencies, CUDA or GCC.

### Component declarations

`cmake/Targets.cmake` provides `panda_add_component`. Components default to
`STATIC`; the helper also accepts `OBJECT`. Production modules are static libraries;
test replacement objects use the separate `panda_add_mock` helper.

```cmake
panda_add_component(panda_tools
        ALIAS Panda::Tools
        INCLUDE_DIRECTORY "${PROJECT_SOURCE_DIR}/include/tools"
        SOURCES gui/Window.cpp gui/GlfwSession.cpp
        LIBRARIES PUBLIC Panda::Core PRIVATE glm::glm glfw)
```

`ALIAS` optionally declares a public target name. The required `INCLUDE_DIRECTORY`
exposes the stable public headers; relative paths are
resolved from the declaring source directory. `LIBRARIES` uses ordinary CMake
visibility groups.

The helper supplies C++23, the project's unity setting, module-scan configuration
and private quality checks for compiled components. Formatting discovers `.hpp`
files under the declaring source directory and public include directory; source
lists contain implementation files. Component-specific archive names, definitions
and exceptional settings remain ordinary target commands next to the declaration.
Tests and examples reuse `panda_configure_target` for the same quality setup;
their own helpers retain responsibility for test registration and header discovery.
When tests are enabled, component sources stay in separate translation units even
if unity is requested. Archive-member substitution needs that separation; unity
builds without tests still combine sources normally. Analysis continues to require
unity OFF.

Windows Ninja configuration prepares x64 MSVC before `project()` when `cl` is
selected, or when no compiler was selected. It reuses an existing developer
environment or finds the latest C++ desktop installation through `vswhere` and
calls `VsDevCmd.bat`. The build directory stores the selected include/library/tool
paths; compiler, linker and analyzer launchers restore them in later processes.
An ordinary PowerShell can therefore configure, build, or invoke Ninja directly.
The installed C++ workload, Windows SDK and quality tools remain prerequisites.
An explicit GCC or Clang selection bypasses this setup. Source consumers whose
parent project already selected its compiler keep the parent's setup. Recreate
the build directory when replacing its recorded toolchain/SDK installation.

## Dependency boundary

### Examples

[UC Create a buffer](../use-cases/create-buffer.md) and [UC Upload bytes into a
buffer](../use-cases/upload-buffer.md) show the public allocation and upload
operations. Allocation publishes an Engine-owned resource without submitting GPU
work; upload is a separate ordered submission.

`PANDA_BUILD_EXAMPLES` (OFF by default) enables Engine, Tools, Window, Scene,
Physics, Import and SceneIO so the in-tree examples can build together. It does
not enable CUDA or benchmarks. [`simple_scene`](../../examples/simple_scene/README.md)
[`minimal_frame`](../../examples/minimal_frame/README.md) creates a local Window,
creates a Vulkan Engine that borrows it, then renders an empty `RenderView` with
an explicit background color until one submitted frame is presented. Skipped,
suspended and pending-recreation frames continue through the window event loop.
[`simple_scene`](../../examples/simple_scene/README.md) remains the fuller
introduction: it creates and uploads standard cube geometry, then passes camera
and draw data to the renderer each frame. Both use Core for rendering; no scene
or ECS library is required.

[The scene hierarchy example](../../examples/scene_hierarchy/README.md) puts
meshes, a camera and a directional light into Scene objects and renders snapshots
from `Scene::createRenderView()`. Its animated hierarchy demonstrates local
transforms and derived world transforms.

The [`application`](../../examples/application/README.md) example imports and
persists a model using the same importer and scene file I/O libraries.

When `PANDA_BUILD_CUDA=ON`, the compute example also includes its CUDA backend
and application-owned CUDA20 kernel. It links `Panda::Cuda` and is a runnable
example, not a CTest case. With CUDA off, the Vulkan backend remains available and
CMake does not discover the CUDA Toolkit or enable the CUDA language.

Tools provides platform-neutral camera construction, debug drawing and image
writing. The separate Window target provides the GLFW wrapper. Core has no
dependency on either add-on or on a display. GLFW is discovered only when Window
is enabled. A Core-off build needs no window-system packages,
Vulkan SDK or shader tools. An engine build requires Vulkan development headers
and the loader link library.
It also requires `glslc` and `spirv-val` to compile the built-in Vulkan 1.3 shaders,
validate their SPIR-V, and embed the result in Core. `Panda::Core` exposes Vulkan-Hpp
types only where the public interface carries a native Vulkan value or borrowed
handle, such as `WindowSurface`; buffer and texture descriptions use Panda-owned
types. Runtime consumers need the Vulkan loader and driver,
not the shader tools. The implemented renderer draws application-described mesh
layouts to a window surface or fixed offscreen target and can read offscreen
results as RGBA8 bytes; image encoding remains the application's responsibility.
It imposes no common application-lifetime interface.

### Window wrapper

The optional `Panda::Window` target is selected by `PANDA_BUILD_WINDOW` (OFF by
default). It is separate from the platform-neutral Tools target. Tests do not enable
it implicitly; full test presets select it explicitly. Its API is in
[`panda/window/Window.hpp`](../../include/window/panda/window/Window.hpp).
`Window::create` returns a move-only owner through `std::expected`; recoverable
errors own the operation, description and native GLFW status. Size/minimization,
close-state queries and event processing also return expected results. Ordinary
absence is not used to hide failures.

Creation, use, movement and destruction require the main thread and must not occur
inside callbacks. Result-returning operations report `InvalidArgument` for wrong-thread
use before calling GLFW. Moving or destroying a `Window` on the wrong thread is fatal.
A moved-from object permits only destruction and `isValid()`.
Panda exclusively owns GLFW initialization/termination and its error callback
while windows are alive; the callback that preceded the session is restored at
the end. Multiple windows share that session, so releasing one never destroys
another. Do not independently manage GLFW or replace its error callback during
this lifetime. Window creation resets window hints and requests no OpenGL context.

Window sizes are current content dimensions in screen coordinates; minimization
uses framebuffer extent and iconification. A platform error remains distinct from
a zero-sized framebuffer. Negative dimensions from GLFW are returned as operation
errors rather than fatal diagnostics. `GLFW_NOT_INITIALIZED` during a live Panda
session is fatal. `waitForEvents` requires a live window and can block
indefinitely. Native window identities are borrowed and may be reused after
destruction. This wrapper does not create Vulkan surfaces or implement rendering.

### Accepted dependencies

| Role            | Accepted choice                 | Exposure                                                                                           |
|-----------------|---------------------------------|----------------------------------------------------------------------------------------------------|
| Vulkan binding  | Vulkan-Hpp                      | Public values, flags and borrowed `vk` handles; private `vk::raii` owners                          |
| Shader metadata | SPIRV-Reflect                   | Private shader-load validation                                                                     |
| Windowing       | GLFW                            | Private window/input implementation                                                                |
| Engine math     | GLM                             | Public value types with a documented layout/configuration contract                                 |
| Scene parser    | nlohmann/json                   | Private to SceneIO; see the [scene specification](contracts/scene.md#persistence-import-and-tools) |
| Image codec     | `stb_image` / `stb_image_write` | Private to Import image decoding and Tools image writing, with a restricted feature set            |
| Model import    | Assimp                          | Private to `Panda::Import`; default Assimp importers                                               |
| GUI             | Dear ImGui                      | Core context and Vulkan overlay; opt-in per Engine, with platform input behind `WindowSurface`     |
| Physics         | Panda code                      | No external physics engine                                                                         |
| GPU allocation  | Panda code                      | No VMA; limited allocation design in the resource contract                                         |

A JSON parser does not imply automatic serialization of C++
objects. Support libraries do not implement lighting, shadows, AA, or simulation.
Do not carry Boost or other legacy dependencies forward automatically; prefer the
standard library for ordinary utilities without inventing replacement frameworks.

Dependency origins: [nlohmann/json](https://github.com/nlohmann/json), [stb](https://github.com/nothings/stb),
[Assimp](https://github.com/assimp/assimp), [Dear ImGui](https://github.com/ocornut/imgui).

### Native graphics API without macro leakage

Use Vulkan-Hpp values, flags and borrowed `vk` handles in Panda signatures.
Any future native Vulkan work entry point must keep command-buffer ownership in
Panda and make borrowing explicit. Convert to Vulkan C types only at loader/GLFW ABI
boundaries and their external stubs. Required SDK headers/link dependencies are
supplied by the target. Vulkan-Hpp is included in the supported Vulkan SDK.

Use `vk::raii` for Vulkan object owners in Panda implementation files. Keep plain
`vk` handles for borrowed swapchain images and command buffers whose pool owns
their allocation. RAII device children borrow their parent's dispatcher; borrowed
command buffers use Hpp's default static dispatcher to record commands through the
linked Vulkan loader. The device and instance must outlive their children.
GPU completion and presentation retirement remain
explicit prerequisites for destruction, as defined by the resource contract.

Configure Vulkan-Hpp privately with `VULKAN_HPP_NO_EXCEPTIONS` and
`VULKAN_HPP_NO_CONSTRUCTORS`. The RAII context uses the linked loader's
`vkGetInstanceProcAddr`, with `VULKAN_HPP_ENABLE_DYNAMIC_LOADER_TOOL=0`, so library
substitution also controls dynamically dispatched calls in unit tests. Factory
results remain `vk::ResultValue` internally: the creation adapter converts them
to Panda's `Result<T>` and detaches failed outputs before a wrapper can destroy
them. Instance and device creation check the native result before adoption,
because adopting those handles also loads a dispatcher. Optional instance
services use `std::optional` to distinguish absence from a live owner. Do not
enable Hpp's expected-return mode without checking that failure ownership
guarantee against the selected headers. Count/fill enumeration checks each native
result before reading output counts or entries, retries `eIncomplete`, and checks
the returned size against capacity only after success. This avoids Hpp's
nonthrowing enhanced enumerators inspecting undefined outputs after an error.

Every Core translation unit initializes `VulkanHpp.hpp` before a public Panda
header can include Vulkan-Hpp. This also applies to CPU-only allocator sources
using the shared Error header. Unity batches must begin with the same private
configuration as ordinary translation units; include order must not select
Vulkan-Hpp's default assertion or loader settings for part of Core.

Do not define Panda's private Hpp configuration macros for consumers. Public
headers use ordinary Vulkan-Hpp in the default `vk` namespace. A consumer using a
different Hpp configuration needs a specific compatibility check before support
is claimed. Public flags and borrowed handles do not transfer RAII ownership,
enable optional device features or bypass Panda's resource-use validation.

GLM is consciously exposed. Use explicit projection conventions rather than forcing
global handedness/depth macros. The accepted
[math contract](contracts/scene.md#transforms-and-camera-conventions) defines packed
types and compatible configuration; implementation probes must check those layouts.
Do not silently accept ABI-changing consumer macros.

The source build pins GLFW `3.4` (when Window is enabled), GLM `1.0.3`, and
GoogleTest/gMock `1.18.0` (when tests are enabled) through CPM. When Tools or
Import is enabled, it fetches stb commit `9600522de53973336fa033a289858a4354cbb04c`
(`stb_image` 2.32 and `stb_image_write` 1.18). Import uses `stb_image` for model
textures and Radiance HDR environment images; Tools uses `stb_image_write` for
PNG/BMP/JPEG output. The upstream headers are public domain or MIT licensed; no
other stb features are built into Panda. GLFW is static
independently of the parent's `BUILD_SHARED_LIBS`; GLM keeps its upstream default
library build enabled.
Dependency tests, examples, documentation and installation are disabled where
available. Native GLFW backends keep upstream defaults (Win32 on Windows, X11
and Wayland on Linux). GLM retains automatic detection, with fast math and
language extensions disabled; no Panda-wide SIMD or layout macros are imposed.
GLM usage requirements are public and GLFW's are private to Panda targets.
Preserve GLFW's zlib/libpng and GLM's MIT notices in the fetched source trees.

## Shader and asset deployment

Compile built-in GLSL to SPIR-V during the build and embed the bytes in the library.
The first cube needs no external shader directory or special working directory.

Provide CMake integration to compile application shaders and generate target-local
embedded resources. Track include dependencies and avoid basename collisions. The
helper uses Python 3 at build time to write the generated C++ header; builds that do
not call it need no Python dependency. The
[shader specification](contracts/rendering.md#build-loading-and-reload-boundary) defines
the generated C++ lookup interface.

Building GLSL needs `glslc`, normally supplied by the Vulkan SDK. Running a release
application needs neither the GLSL compiler nor the development SDK. Optional reload
explicitly supplies source/compiler paths and keeps the last valid program on failure.
Driver pipeline creation and caching remain runtime responsibilities.

Models/textures use an explicit application-selected asset root and portable relative
references. Panda does not silently copy arbitrary project assets or discover them
through process working-directory assumptions. Examples show a simple application-owned
asset deployment rule; no engine edits are needed.

## C++23 and CUDA20 with one host toolchain

Keep the engine-facing facade and native adapter separate:

- `Panda::Cuda` exposes C++23 APIs and converts native statuses into Panda errors.
- A private C++20 adapter uses plain structures, native handles, and status values.
  It does not include renderer/scene/ECS headers or `std::expected`.
- The adapter does not link a target that transitively requires `cxx_std_23`;
  linking it against the core would defeat this compilation boundary.
- Runtime API interop calls can live in ordinary host `.cpp` files. Panda does not
  need `.cu` files merely to import memory, manage a stream, or synchronize it.
- Only actual kernel targets enable the CUDA language/NVCC. An application's `.cu`
  target uses CUDA20 and the same supported host compiler family, through narrow
  application-owned declarations shared with its C++23 code.

`panda::cuda::queryAvailability()` reports `Available`, `NoDriver` or `NoDevice`;
other Runtime initialization failures return an error with the native code. It may
initialize and block. The query only reports runtime availability; `Session`
matches a CUDA device to the selected Vulkan device, and `SharedBuffer` imports
and synchronizes an external buffer. The
[`compute` example](../../examples/compute/README.md) owns its CUDA kernel and
plain-data C++20 boundary.

No owning STL containers, `std::function`, engine object graph, or exceptions cross
the native adapter boundary. This is a source-level boundary using a compatible host
compiler/runtime, not a universal C ABI or plugin interface.

The optional module links `CUDA::cudart_static`; do not initialize CUDA from global
constructors or add a direct eager link to `CUDA::cuda_driver`. Runtime/device
absence is reported by the optional module and does not disable ordinary Vulkan
rendering.

`PANDA_BUILD_CUDA=ON` uses `FindCUDAToolkit` without enabling the CUDA language,
as documented by
[CMake](https://cmake.org/cmake/help/latest/module/FindCUDAToolkit.html).
The Panda module itself needs the toolkit but not NVCC; an application `.cu` target
needs NVCC and a host compiler supported by that toolkit. CUDA OFF skips toolkit
discovery. Panda cannot guarantee startup for arbitrary additional CUDA-dependent
libraries linked by an application.

## Build requirements and tested configurations

The source requires CMake 3.28 or newer. The checked-in presets use Ninja; other
CMake generators can be selected by a consumer. Engine targets request C++23 and
require a Vulkan 1.3 development SDK, `glslc` and `spirv-val` at build time. The
runtime needs the Vulkan loader and a compatible driver, but not the shader tools.
Window requires GLFW and the development files for the selected platform backend.
Physics is CPU-only and does not require Vulkan, a display or CUDA. CUDA requires
the CUDA Toolkit only when `PANDA_BUILD_CUDA` is enabled. An application-owned
CUDA kernel also requires NVCC.

The workflows exercise these configurations. They are tested combinations, not
minimum compiler or standard-library versions and not a promise for every version
of each toolchain.

| Environment         | CI toolchain selection                                                | Scope                                                                   |
|---------------------|-----------------------------------------------------------------------|-------------------------------------------------------------------------|
| Ubuntu 26.04        | GCC 16; CMake 4.4.3; Ninja 1.13.2; Vulkan 1.4.341.0 development files | CPU tests, coverage and C++ quality; CUDA test jobs add Toolkit 13.4.92 |
| Ubuntu 26.04        | Clang 22; CMake 4.4.3; Ninja 1.13.2                                   | CPU tests; CUDA analysis adds Toolkit 13.4.92                           |
| Windows Server 2025 | MSVC; CMake 4.4.3; Ninja 1.13.2; Vulkan SDK 1.4.341.0                 | CPU tests and C++ quality; CUDA test jobs add Toolkit 13.4.92           |

The workflows and exact CI tool selections are in the
[test workflow](../../.github/workflows/tests.yml),
[quality workflow](../../.github/workflows/quality.yml) and
[setup action](../../.github/actions/setup/action.yml). The Windows MSVC build was
also checked with toolset 19.51.36260. CI installs CUDA 13.4.92 for the GCC and
MSVC host configurations. These build and test jobs do not prove CUDA/Vulkan
handoff behavior on every GPU; hardware requirements and evidence are owned by the
[compute contract](contracts/compute.md). The hosted coverage job uses Mesa
lavapipe for its Vulkan system path.

The C++23 library must provide the facilities used by the engine. CMake probes
`std::stacktrace` when stack traces are enabled; ordinary compilation checks the
other used language and library features. For exact preset definitions and test
commands, see the [quality policy](../development/quality.md) and
[test guide](../development/testing.md).

## Dependency pins and notices

When support libraries are first needed, check current upstream releases and
centralize their declarations in `cmake/Dependencies.cmake`. Apply the same version
review to CPM itself. Pin an explicit release tag, or a full immutable commit when
upstream provides no release tags, and record the upstream version; retain the hash
supplied by the upstream CPM bootstrap. Keep Vulkan
headers/Hpp compatible. Reuse a compatible parent-provided target; reject incompatible
versions/configurations clearly instead of creating another conflicting copy.

The task introducing a dependency records its version, license/notices, enabled
features and relevant probe results. Selecting a patch revision within an approved
dependency set is implementation maintenance, not permission to choose a different
library or major API.
Review transitive importer/codec dependencies too. Preserve notices; an old
reference pin is not evidence that a version is appropriate today.

No Panda license is selected by this contract. The maintainer chooses that before
public release, separately from preserving third-party notices.
