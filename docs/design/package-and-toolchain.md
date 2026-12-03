# Package and toolchain contract

Accepted package specification. Toolchains are candidates until the required probes
pass; [the plan](../development/PLAN.md) records implementation progress.

## Source package first

Start with CPM and ordinary `add_subdirectory` consumption of static libraries.
Defer a prebuilt SDK, stable binary ABI, engine DLL/plugin distribution, and an
install/export package. Source consumption satisfies the initial integration goal
without adding a second distribution workflow. Static Panda libraries do not imply
static linking of every OS/driver/dependency library.

| Target                 | Public entry point                                         | Build selection                         |
|------------------------|------------------------------------------------------------|-----------------------------------------|
| `Panda::Panda`         | `panda/Panda.hpp`, engine, geometry and math headers       | `PANDA_BUILD_ENGINE`                    |
| `Panda::Scene`         | `panda/scene/Scene.hpp`                                    | `PANDA_BUILD_SCENE`                     |
| `Panda::Import`        | `panda/import/Importer.hpp`                                | `PANDA_BUILD_IMPORT`, requires Scene    |
| `Panda::SceneFileIO`   | `panda/scene/SceneFile.hpp`                                | `PANDA_BUILD_SCENE_FILE_IO`, requires Import |
| `Panda::Tools`         | `panda/tools/camera/Navigation.hpp`, `panda/tools/debug/Draw.hpp` | `PANDA_BUILD_TOOLS`                     |
| `Panda::Window`        | `panda/tools/gui/Window.hpp`                               | `PANDA_BUILD_WINDOW`                    |
| `Panda::Cuda`          | `panda/cuda/Cuda.hpp`                                      | `PANDA_BUILD_CUDA`                      |
| `Panda::All`           | Configured production targets; no umbrella header          | Always available as an interface target |

Core, Tools, the CUDA availability facade and the first CPU identity/transform
slice of Scene are implemented. Scene starts
empty and provides runtime handles, scene-lifetime object IDs, names, TRS hierarchy,
cached world matrices, perspective and orthographic cameras, directional lights,
and render-view snapshots. Optional Import and SceneFileIO provide model import
and portable scene files. Physics remains planned.
The C++ scene API lives in `panda::scene`, including `Scene`, `Entity`, `ObjectId`,
`MeshInstance`, `PerspectiveCamera`, `OrthographicCamera` and `DirectionalLight`.
Shared renderer resources and math remain in `panda`; `Panda::Scene` is the CMake
target name.
Engine defaults to ON to retain the full source build. Core owns the mesh data,
CPU math and primitive generators; there is no separate Geometry target or build
switch. The internal Base library provides common errors and diagnostics through
Core; consumers do not select or link Base separately. With `PANDA_BUILD_ENGINE=OFF`,
the Core APIs and GLM are omitted, along with Vulkan, GLFW, shader tools and CUDA
discovery unless another selected module needs them. Disabled add-ons expose no
usable public target and trigger no discovery of their exclusive dependencies.
Scene, Tools, Window and CUDA publicly depend on Core. Dear ImGui is a Core
dependency; `EngineOptions::enableImGui` opts into its context and rendering
overlay. Window input stays behind the `WindowSurface` hooks, and Core does not
depend on GLFW. `Panda::Tools` provides scene-independent camera and debug-draw
utilities. `Panda::Window` is the optional static GLFW window wrapper and remains
usable without Scene or the ImGui feature.

`Panda::Cuda` is an optional static module with a C++23 availability query and a
private C++20 Runtime adapter for device matching and importing one Panda-owned
dedicated external buffer. Cross-API synchronization remains planned.
`Panda::All` is an interface convenience that links every production target enabled
by the current configuration. It does not enable modules or discover dependencies.
Applications can start with `Panda::All` and later link specific targets; their
transitive requirements already provide the lower-level libraries.
Production libraries follow module responsibilities, not unit-test boundaries.
Tests can supply mock object files for individual implementations while linking
the same module archives as applications;
see [controlled dependencies](../development/testing.md#controlled-dependencies).

Keep module headers under `include/<module>/panda` and implementations under
`src/<module>`, plus `shaders/` and `cmake/`. Core headers are grouped under
`panda/base`, `panda/geometry`, `panda/math`, `panda/resources`, `panda/rendering`,
`panda/submission`, `panda/interop` and `panda/vulkan`; the C++ namespace remains
`panda`. The internal Base implementation owns `panda/base/Error.hpp`, `StrongAlias`
and diagnostics under `include/base/panda`, with sources in `src/base`; it has no
public alias. Core owns mesh payload, vertex-layout, primitive-generator and math
headers under `include/core/panda`, with implementations under `src/core` and
`src/core/geometry`. `Panda::Panda` is the only target for these features.
`panda/base/Error.hpp`
has no Vulkan dependency, while `panda/vulkan/Error.hpp` owns Vulkan error conversion.
Compiled targets are linked once through the normal target graph; Core and add-ons
do not embed their objects.
Introduce examples, engine tests, and
benchmark directories when their contents exist, not as empty design scaffolding.
Never include `legacy/` in new targets. `.agents/` is maintenance infrastructure,
not part of the runtime package.

## Build configuration

Module selection switches use `PANDA_BUILD_<MODULE>`. Engine defaults to ON to
preserve the complete source build; implemented add-on switches default to OFF.
Geometry and math are part of Core and have no separate switches. The remaining
build defaults are:

- `PANDA_BUILD_EXAMPLES`, `PANDA_BUILD_TESTS`, `PANDA_BUILD_BENCHMARKS`, `PANDA_BUILD_DOCS`.
- `PANDA_ENABLE_SHADER_RELOAD`, `PANDA_ENABLE_UNITY`.

Functional documentation uses the opt-in `PANDA_BUILD_DOC_CHECKS` switch and
`panda_check_diagrams` target. The `docs-checks` preset instead selects
`PANDA_DOCS_ONLY` to configure only that tooling, without a C++ compiler or engine
dependencies. Node.js/npm are required only for these checks; their parser packages
are pinned and installed in the build directory. See
[functional documentation](../development/functional-documentation.md#maintenance-and-review)
for local commands and check scope. `PANDA_BUILD_DOCS` remains the Doxygen API target.

Warnings-as-errors, clang-tidy, cppcheck and clang-format checks are independently
selectable. They default to ON for top-level Panda development and OFF when Panda
is included by an application. The quality build enables all four.
`PANDA_SEPARATE_STATIC_ANALYSIS` moves C++ analysis from compilation to the explicit
`panda_static_analysis` target, using the exported compilation database. CI quality
presets enable this mode; local quality presets retain integrated analysis. An example
requested with a disabled required module fails configuration clearly.

`PANDA_BUILD_TESTS=ON` builds tests for the selected targets and does not enable
Tools or the engine. Full test, fast and quality presets select their intended
modules explicitly. `PANDA_BUILD_CUDA` stays explicit so CPU test configurations
need no toolkit discovery. `PANDA_BUILD_TOOLS` defaults to OFF. CTest labels select
execution levels independently of which suites are built. `PANDA_BUILD_BENCHMARKS`
requires Tools for its window.

An external CMake application adds Panda through CPM or `add_subdirectory`
and links Core for rendering, CPU math and shape generators. The
[direct rendering example](../../examples/simple_scene/README.md) shows the
public rendering calls without CUDA or Scene.

```cmake
target_link_libraries(my_application PRIVATE Panda::Panda)
```

`Panda::Panda` supplies the engine, mesh contract, transforms, projections and
shape generators. Common error and diagnostic support arrives through the internal
Base dependency. Tests may stay enabled with Engine disabled to exercise the
independent Base support.

```cpp
#include <panda/base/Error.hpp>
#include <panda/diagnostics/Logger.hpp>

const auto error = panda::makeError(panda::ErrorCode::InvalidArgument, "bad input");
panda::log::error("{}", error.message);
```

```cpp
#include <panda/Panda.hpp>

const auto cube = panda::createCubeGeometry();
const auto model = panda::createModelMatrix({});
const auto projection = panda::createPerspectiveProjection(1.0F, 16.0F / 9.0F, 0.1F, 100.0F);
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
        LIBRARIES PUBLIC Panda::Panda PRIVATE glm::glm glfw)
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

[`buffer_allocation`](../../examples/buffer_allocation/README.md) demonstrates
headless Engine-owned allocation, Buffer diagnostics and RAII shutdown through the public
API. It uses Core only and submits no GPU work.

`PANDA_BUILD_EXAMPLES` (OFF by default) implicitly enables `Panda::Panda`,
`Panda::Tools`, `Panda::Scene`, `Panda::Import` and `Panda::SceneFileIO`, so every
non-CUDA example is built without individually selecting its required components.
It also adds the headless `buffer_allocation`,
`error_handling` and `offscreen_rendering` examples. [`simple_scene`](../../examples/simple_scene/README.md)
creates a local Window without an OpenGL context, then a Vulkan Engine borrowing
that window. It creates and uploads standard cube geometry, then passes camera and
draw data to the renderer each frame. The renderer uses Core only; no scene or ECS
library is required. The loop polls events or waits for an event while the
framebuffer is suspended. Closing the window ends the loop; destruction releases
the Engine before the Window, including failure or exception unwinding. Creation,
event and frame errors are logged and return a failing process exit status.

[`scene_demo`](../../examples/scene_demo/README.md) puts meshes, a camera and a
directional light into scene objects and renders snapshots from
`Scene::createRenderView()`. An animated hierarchy demonstrates shared meshes and
derived world transforms.

The [`application`](../../examples/application/README.md) example imports and
persists a model using the same importer and scene file I/O libraries.

When `PANDA_BUILD_CUDA=ON`, the same example switch also builds
[`cuda_connection`](../../examples/cuda_connection/README.md). It links
`Panda::Cuda` and an application-owned CUDA20 kernel; it is a runnable example,
not a CTest case. With CUDA off, no CUDA toolkit or compiler is discovered for
examples.

The optional Tools component provides the GLFW window wrapper and stateless camera
construction helpers. Core has no dependency on Tools or a display. GLFW is discovered
only when Tools is enabled. An Engine-off build needs no window-system packages,
Vulkan SDK or shader tools. An engine build requires Vulkan development headers
and the loader link library.
It also requires `glslc` and `spirv-val` to compile the built-in Vulkan 1.3 shaders,
validate their SPIR-V, and embed the result in Core. `Panda::Panda` exposes Vulkan-Hpp
types only where the public interface carries a native Vulkan value or borrowed
handle, such as `WindowSurface`; buffer and texture descriptions use Panda-owned
types. Runtime consumers need the Vulkan loader and driver,
not the shader tools. The implemented renderer draws application-described mesh
layouts to a window surface or fixed offscreen target and can read offscreen
results as RGBA8 bytes; image encoding remains the application's responsibility.
It imposes no common application-lifetime interface.

### Window wrapper

The implemented `Panda::Tools` target is selected by `PANDA_BUILD_TOOLS` (OFF by
default). Tests do not enable it implicitly; full test presets select it explicitly.
Its window API is in
[`panda/tools/gui/Window.hpp`](../../include/tools/panda/tools/gui/Window.hpp).
`Window::create` returns a move-only owner through `std::expected`; recoverable
errors own the operation, description and native GLFW status. Size/minimization
queries and event processing also return expected results. Ordinary absence is
not used to hide failures.

Creation, use, movement and destruction require the main thread and must not occur
inside callbacks. A moved-from object permits only destruction and `isValid()`.
Panda exclusively owns GLFW initialization/termination and its error callback
while windows are alive; the callback that preceded the session is restored at
the end. Multiple windows share that session, so releasing one never destroys
another. Do not independently manage GLFW or replace its error callback during
this lifetime. Window creation resets window hints and requests no OpenGL context.

Window sizes are current content dimensions in screen coordinates; minimization
uses framebuffer extent and iconification. A platform error remains distinct from
a zero-sized framebuffer. Negative dimensions from GLFW are returned as operation
errors rather than fatal diagnostics. `waitForInput` requires a live window and can block
indefinitely. Native window identities are borrowed and may be reused after
destruction. This wrapper does not create Vulkan surfaces or implement rendering.

### Accepted dependencies

| Role            | Accepted choice         | Exposure                                                                                                          |
|-----------------|-------------------------|-------------------------------------------------------------------------------------------------------------------|
| Vulkan binding  | Vulkan-Hpp              | Public values, flags and borrowed `vk` handles; private `vk::raii` owners                                         |
| Shader metadata | SPIRV-Reflect           | Private shader-load validation                                                                                    |
| Windowing       | GLFW                    | Private window/input implementation                                                                               |
| Engine math     | GLM                     | Public value types with a documented layout/configuration contract                                                |
| Scene parser    | nlohmann/json           | Private to SceneFileIO; see the [scene specification](contracts/scene.md#persistence-import-and-tools) |
| Image codec     | `stb_image` / `stb_image_write` | Private to Import image decoding and Tools image writing, with a restricted feature set          |
| Model import    | Assimp                  | Private to `Panda::Import`; default Assimp importers                                                                   |
| GUI             | Dear ImGui               | Core context and Vulkan overlay; opt-in per Engine, with platform input behind `WindowSurface`                 |
| Physics         | Panda code              | No external physics engine                                                                                        |
| GPU allocation  | Panda code              | No VMA; limited allocation design in the resource contract                                                        |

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

The source build pins GLFW `3.4` (when Tools is enabled), GLM `1.0.3`, and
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

The implemented `panda::cuda::queryAvailability()` reports `Available`,
`NoDriver` or `NoDevice`; other Runtime initialization failures return an error
with the native code. It may initialize and block. This query does not select a
device, create a session, or establish Vulkan/CUDA interop. The
[`cuda_connection` example](../../examples/cuda_connection/README.md) owns its
kernel and plain-data C++20 boundary. Its CUDA target defaults to CMake's
`native` architecture detection. Set `CMAKE_CUDA_ARCHITECTURES` (or `CUDAARCHS`)
explicitly to build without detecting a GPU; CI uses architecture 89.

No owning STL containers, `std::function`, engine object graph, or exceptions cross
the native adapter boundary. This is a source-level boundary using a compatible host
compiler/runtime, not a universal C ABI or plugin interface.

Use `CUDA::cudart_static` behind the optional adapter, explicit initialization,
and no direct eager link to `CUDA::cuda_driver`. Do not initialize CUDA from global
constructors. Avoiding a shared cudart dependency **does not itself prove** startup
without an NVIDIA driver: the unavailable-driver probe must establish that behavior.
Do not silently introduce a plugin loader if the simple approach fails.

CUDA OFF skips toolkit discovery entirely. CUDA ON can use `FindCUDAToolkit` without
enabling the CUDA language, as documented by
[CMake](https://cmake.org/cmake/help/latest/module/FindCUDAToolkit.html).
Application kernel targets must use compatible toolkit/runtime linkage. Panda cannot
guarantee startup for arbitrary additional CUDA-dependent libraries linked by an app.

## Candidate toolchains

These are **probe candidates**, not minimum supported versions or successful builds.
Use one exact host toolchain per build and reuse it as NVCC's host compiler.

| Job                       | Initial candidate                                                       | Language modes                                           |
|---------------------------|-------------------------------------------------------------------------|----------------------------------------------------------|
| Windows x64               | Windows 11; VS 2022 Build Tools, MSVC 19.38/STL; CUDA 13.4 when enabled | Engine C++23 feature set; native adapter and `.cu` C++20 |
| Linux x64                 | Ubuntu 24.04; GCC 16/libstdc++ 14; CUDA 13.4 when enabled               | Engine C++23; adapter/NVCC C++20                         |
| Additional Linux analysis | Clang 22 with the same libstdc++ 14; CUDA OFF initially                 | Non-unity C++23 analysis/build                           |

CMake 3.28 or newer and Ninja are the initial build-tool candidates. A newer Vulkan
SDK may build a Vulkan 1.3-targeted engine; unchecked newer API use must not silently
raise the runtime requirement. Pin exact SDK/toolchain patches in foundation evidence,
not a moving "latest" CI download.

Before freezing a toolchain, check NVIDIA host-compiler support and standard-library
requirements against the exact toolkit release, then compile/link/run the probe.
[Linux support](https://docs.nvidia.com/cuda/cuda-installation-guide-linux/index.html#host-compiler-support-policy),
[Windows support](https://docs.nvidia.com/cuda/cuda-installation-guide-microsoft-windows/index.html#system-requirements).

Older MSVC toolsets may need `/std:c++latest` for C++23 facilities. Check the actual
CMake-generated flags/feature macros without propagating that mode to NVCC. Probe
`std::expected` and its used operations and the other library facilities Panda uses;
do not assume complete C++23 support or require modules/C++26 features.
[MSVC STL history](https://github.com/microsoft/STL/wiki/VS-2022-Changelog),
[libstdc++ status](https://gcc.gnu.org/onlinedocs/libstdc++/manual/status.html).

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

## Package verification

Run each check in the task that introduces the relevant capability; foundation
work does not require an unimplemented renderer.

1. Build the core with add-ons OFF and CUDA absent: no CUDA discovery or legacy
   includes. Verify package use in a real application during integration.
2. Compile the used C++23 facilities and C++20 adapter with one host toolchain;
   compile/link a minimal NVCC CUDA20 producer across a plain-data boundary.
3. Inspect actual compiler commands, host identity, STL/runtime settings, and
   Debug/Release linkage; no unsupported-compiler bypass flags.
4. Start a CUDA-enabled sample without an available CUDA driver/device and keep
   rendering when CUDA is optional. Test both OS paths and process library dependencies;
   an explicitly required CUDA case fails clearly.
5. Compile the public headers with GLM and ordinary Vulkan-Hpp; check any
   application-specific Hpp configuration before claiming it is supported.
6. Render embedded built-in/application shaders from another working directory with
   the compiler absent at runtime; verify include-triggered shader rebuilding.
7. Check optional-module isolation, ordinary/unity builds, and target-scoped diagnostics.

These probes do not replace the later GPU interop proof. Failure reopens the affected
candidate before dependent expansion; it does not authorize silently lowering all
of Panda to C++20 or requiring a second host compiler.
