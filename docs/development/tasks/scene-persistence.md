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

- Windows `msvc-quality`, public header isolation, formatting and
  `clang-cuda-analysis-windows` passed. `msvc-fast` built all enabled targets,
  including the multi-source application. Full CTest reported 782 passes,
  5 skips and no failures out of 787 tests.
- Ubuntu under WSL passed `gcc-quality`, public header isolation, formatting,
  `clang-cuda-analysis` and `gcc-fast`. Full CTest reported 779 passes,
  8 skips and no failures out of 787 tests.
- The Linux GCC `gcc-unity` preset built successfully, including `Panda::Scene`
  and `Panda::Example::App`.
- The Scene system test passed on both platforms. It checks ID reuse for copies
  of a mesh handle, distinct runtime IDs for newly created meshes and preservation
  of the saved asset ID across reconstruction.
- `gcc-docs` generated the public API documentation. The documentation checker
  checked 93 Markdown files; `docs-checks` validated 46 Mermaid diagrams.
- Tool versions: CMake 4.4.2 and ccache 4.13.6 on Windows; CMake 4.2.3 and
  ccache 4.12.3 on Ubuntu; clang-format 22.1.8 and 22.1.2 respectively. Both
  ccache configurations were enabled and recorded cache hits.

Learning: Explain why Panda exposes a document conversion API while the
application chooses JSON, asset records and storage, and what remains unchanged
when `Scene::fromDocument` fails.
