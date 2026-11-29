# Graphics-only consumer integration

Order, dependencies and status: [plan](../PLAN.md).

## Scope

Demonstrate Panda's supported source-package workflow in an external graphics
application. The consumer uses `Panda::Panda` for mesh creation, uploads and direct
rendering, without requiring CUDA, Scene, Import or Physics.

Non-goal: No prebuilt SDK, install/export workflow, compute, persistence, asset
import, editor, physics or legacy replacement.

Interface: The existing `Panda::Panda` CMake target and public direct-renderer API;
use `Panda::Tools` only for its optional window helper.

Paths: consumer CMake project, `examples/`, package documentation and directly
affected use cases.

Specifications: [source package](../../design/package-and-toolchain.md#source-package-first),
[rendering](../../design/contracts/rendering.md),
[resources](../../design/contracts/resources.md).

## Acceptance

An external `add_subdirectory` consumer configures and builds on Windows and Linux
with CUDA, Scene, Import and Physics disabled. It renders a lit mesh through the
public API and documents the setup, upload lifetime and render loop. This consumer
must work before compute integration or replacement acceptance.

Learning: Trace mesh ownership from the consumer through upload, rendering and
Engine shutdown.

## Current implementation

An external project can enable the engine and the optional Tools window
helper, link `Panda::Panda` and `Panda::Tools`, and build without CUDA or Scene.
The [package contract](../../design/package-and-toolchain.md#source-package-first)
describes CMake consumption. The
[direct rendering example](../../../examples/simple_scene/README.md) shows
the upload and render calls. The separate
[example application](../../../examples/application/README.md) uses Scene
and illustrates application file persistence in the Panda root build.

## Current verification

- The standalone application configured and built on Windows with MinGW/GNU
  16.1 and MSVC 19.51.36260, plus Vulkan 1.4.341. It also configured and built
  in Ubuntu/WSL with GCC 16.0.1 and Vulkan 1.4.341. Ccache was enabled for the
  native builds. The CMake cache confirmed CUDA and Scene OFF; Import and
  Physics have no targets or options.
- The Windows Vulkan run visibly rendered the colored lit cube and closed
  cleanly. Its mesh, upload and render path uses the public `Panda::Panda` API.
- `cmake --preset msvc-fast`, `cmake --build --preset msvc-fast --parallel`
  and `ctest --preset msvc-fast`: 784 tests, 779 passed and 5 skipped for
  output-device and noncoherent-memory availability.
- `.agents/skills/panda-dual-platform-build/scripts/build-wsl.ps1 -Preset gcc-fast
  -RunTests -IncludeSystemTests`: 784 tests, 776 passed and 8 skipped for CUDA
  and memory-type availability.
- `python .agents/skills/panda-project-maintenance/scripts/check_docs.py`:
  92 Markdown files and the task queue checked with no structural errors.
  `git diff --check` passed.

The application was not run against a Linux/WSL display or device. Minimization
and resize recovery were not manually exercised.
