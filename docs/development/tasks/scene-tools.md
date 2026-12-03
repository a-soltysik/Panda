# Scene tools and safe edits

Order, dependencies and status: [plan](../PLAN.md).

## Scope

Make ImGui an opt-in Core feature controlled by `EngineOptions::enableImGui`.
Window and offscreen output use one `RenderFrame` interface; an active frame exposes
the Engine-owned ImGui context and finalizes its draw data when `render(view)` is
called. Headless output supports the same UI rendering without platform input.

Keep camera navigation and spatial debug drawing as small `Panda::Tools` utilities
that do not depend on Scene. Navigation reads ImGui input capture state and returns
a new pose. Debug drawing accepts world-space lines, vectors, points, wire spheres
and labels, with depth testing enabled by default. Lines, vectors and wire spheres
share a `LineStyle` for color, positive world-space thickness and depth testing.
Applications own Scene panels, collect edits during UI drawing and apply them
before building a render view.

The `examples/application` target is the interactive model viewer: browse imported
objects by their parent links, inspect and edit scene objects, create
point/spot/directional lights, move the active camera with configurable keyboard
and mouse bindings, toggle light/active-camera gizmos, and add or clear visible debug
markers. Light/camera gizmos start disabled; an empty marker list adds no marker
geometry.

Non-goal: No ImGuizmo dependency, reflection system, automatic solver save, implicit
buffer mutation or general-purpose shape-authoring framework.

Interface: opt-in Core ImGui frame access; scene-independent camera and debug
utilities; application-owned update-phase editing.

Paths: Core and `WindowSurface` ImGui integration, `src/tools/`,
`examples/application/`, affected tests/mocks and directly affected documentation.
Specifications: [ImGui and prototype utilities](../../design/contracts/scene.md#imgui-and-prototype-utilities), [physics authority](../../design/contracts/physics.md#scene-integration-and-stepping), [resource replacement](../../design/contracts/resources.md#mutation-and-replacement).

## Acceptance

- The Core ImGui feature is opt-in and windowless Engines can render it to an offscreen target.
- Frame callers use one `RenderFrame::render(view)` operation for window and offscreen output.
- Camera and debug utilities build without `Panda::Scene`; camera navigation respects ImGui input capture.
- Line, vector and wire-sphere styles accept a finite positive world-space thickness and keep the existing default appearance.
- The application displays imported models as a hierarchy, allows editing mesh materials, and adds all supported light types.
- Added debug markers are listed in the editor and rendered as world-space geometry after their mesh data is uploaded.
- The application can independently toggle light gizmos and the active-camera frustum; both are off by default.
- Spot gizmos use a circular base and two cone edges; point and spot range shapes are schematic and scaled to one quarter.
- Scene edits remain application-owned and are applied before render-view creation.
- Window unit mocks resolve the GLFW ImGui backend without linking the real window library.

Current verification:

- Toolchains: Windows MSVC 19.51.36260.0; WSL Ubuntu GCC 16.0.1; CMake 4.4.2 and
  ccache 4.13.6 on both platforms. `ccache` was enabled.
- Windows: `msvc-quality`, header isolation, formatting, and
  `clang-cuda-analysis-windows` passed. `msvc-fast` built all targets and full CTest
  passed 837/837 tests; 5 skipped for output-device failure cases and noncoherent
  memory.
- WSL Ubuntu: `gcc-quality`, header isolation, formatting, and
  `clang-cuda-analysis` passed. `gcc-fast` built all targets and full CTest passed
  837/837 tests; 8 skipped for unavailable CUDA/interoperability capabilities and
  noncoherent memory. The instrumented `gcc-coverage` build and `gcc-coverage-all`
  passed 818/818 tests; 4 skipped for unavailable external-buffer handoff and
  noncoherent memory.
- The local `panda_coverage_report` target failed while gcovr 7.2 scanned the
  `panda_window` object with GCC 16's gcov: gcov could not open generated report files
  and gcovr could not resolve its working directory. A per-object fallback report,
  including a separate trace for that Window object, measured 91.14% line coverage
  across 824 changed production lines (73 uncovered and 152 with partial branches).
  This local estimate is not the refreshed Codecov patch result; CI must report on
  the updated commit.
- `check_docs.py` checked 94 Markdown files and the task queue without structural
  errors; `docs-checks` accepted 47 Mermaid diagrams in 102 files.
- `gcc-docs` generated the public API reference without Doxygen errors.
- The maintainer reviewed the running application through screenshots and feedback
  on the hierarchy, debug markers and light gizmos, then explicitly accepted the
  final `LineStyle` and 32-segment spheres. A final automated recapture was
  unavailable because the Windows Computer Use helper's native pipe could not
  connect.

Learning: Trace a UI edit from `RenderFrame` through an `EditorActions` value to the
Scene update, and explain why the same ImGui frame can render headlessly.
