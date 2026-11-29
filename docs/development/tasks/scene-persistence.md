# Scene documents and application persistence

Order, dependencies and status: [plan](../PLAN.md).

## Scope

Add a handle-free `SceneDocument` value representation and `Scene::toDocument` /
`Scene::fromDocument` conversion. Keep format selection, JSON parsing, asset
origins and file I/O in the `Panda::Example::App` application. Scene assigns
numeric `AssetId` values on export. `Scene::exportDocument` returns the document
and its referenced handles together so the app can write their source records.

The scene factory validates document data, resolves references through the
concrete `SceneAssets` list, and returns a new `Scene`.

Non-goals: JSON or filesystem APIs in Panda, arbitrary ECS serialization,
simulation configuration and GPU checkpoints. The example app currently persists
its built-in cube asset only; no tests are added for examples.

Specifications: [Scene persistence boundary](../../design/contracts/scene.md#persistence-boundary),
[rendering resources](../../design/contracts/rendering.md#programs-materials-and-application-resources).

## Acceptance

- Round-trip scene identity, object IDs, hierarchy and edited shared materials
  through the scene document API.
- Reject invalid versions, duplicate/broken IDs, cyclic hierarchies and unresolved
  asset references before returning a scene.
- Build the application target with nlohmann/json private to that target; its
  application document stores the scene and asset origins under the IDs
  assigned by Scene.
- Keep `main.cpp` as an entry point and the application responsibilities in
  separate source files.

## Current verification

- Windows `msvc-quality`, interface-header isolation and formatting checks
  passed. `clang-cuda-analysis-windows` passed with the configured warning that
  the installed CUDA version is newer than Clang's partially supported 12.9.
- Windows `msvc-fast` built all enabled targets. Full CTest passed 798 tests,
  skipped 5 and had no failures out of 803 tests. The skips were two
  file-full simulations and three noncoherent-memory cases.
- Ubuntu under WSL passed `gcc-quality`, interface-header isolation and
  formatting checks. `clang-cuda-analysis` passed with the same CUDA-version
  warning. The full `gcc-fast` build and CTest passed 795 tests, skipped 8 and
  had no failures out of 803 tests. The skips were unsupported external-buffer
  scenarios, CUDA interop cases and noncoherent-memory cases.
- The final `gcc-coverage` build used ccache. `ctest --preset gcc-coverage-all`
  passed 780 tests, skipped 4 and had no failures out of 784 tests.
  `panda_coverage_report` measured 95.2% line, 98.7% function and 83.7% branch
  coverage overall.
- Coverage for the files called out in the review:

  | Source file | Lines | Branches |
  | --- | ---: | ---: |
  | `src/scene/SceneDocumentAdapter.cpp` | 99.2% | 86.4% |
  | `src/scene/SceneState.cpp` | 98.9% | 91.5% |
  | `src/scene/Scene.cpp` | 100.0% | 100.0% |
  | `src/core/vulkan/renderer/RenderViewValidation.cpp` | 100.0% | 94.1% |
  | `src/core/ShaderProgram.cpp` | 100.0% | 74.8% |
  | `src/core/Texture.cpp` | 100.0% | 100.0% |
  | `src/core/Mesh.cpp` | 100.0% | 100.0% |
  | `src/scene/SceneRenderViewBuilder.cpp` | 99.3% | 88.5% |

- Remaining missed lines are defensive paths after document validation or
  private-state invariants: restoring a validated hierarchy/settings/camera,
  exhausting or colliding material IDs, a live entity without its object ID,
  and selecting a camera without a lens. The lens and object-ID states cannot
  be created through the public API.
- `clang-format` and `git diff --check` passed. The scene round-trip system test
  passed on Windows and Linux; it checks scene settings, shared material values,
  asset references, cameras, lights and restored render-view resources.
- `gcc-docs` generated the public API documentation. The documentation checker
  checked 93 Markdown files; `docs-checks` validated 46 Mermaid diagrams.
- Tool versions: CMake 4.4.2 and ccache 4.13.6 on Windows; CMake 4.2.3 and
  ccache 4.12.3 on Ubuntu; clang-format 22.1.8 and 22.1.2 respectively. Both
  ccache configurations were enabled and recorded cache hits.

The coverage follow-up changes tests, fixtures and this task's verification
record. It does not modify production engine code or add tests for examples.

Learning: Explain why Panda exposes a document conversion API while the
application chooses JSON, asset records and storage, and what remains unchanged
when `Scene::fromDocument` fails.
