# Scene Composer example

Order, dependencies and status: [plan](../PLAN.md).

## Scope

The existing `examples/application/` target is the interactive scene-editing
example for this workflow. Its `panda_example_app` target fulfills this task;
the scene editor uses the shared Scene, Import and Tools APIs.

The viewer opens the supplied still-life scene and provides a GUI to browse the
object hierarchy, inspect and edit transforms, materials, cameras and lights,
import models, add each supported light type, and navigate with configurable
camera controls. It also exposes debug visuals and application rendering
settings. Imported models use their materials and textures; the bundled studio
HDR environment supplies image-based lighting and the visible background.

Startup options select a scene to load (`--load`), save the initial scene
(`--save`) or replace the initial model (`--import`). Scene-file round-tripping
and bounded asset resolution are provided by the accepted Scene persistence and
Static asset import tasks. Editor actions are collected during UI drawing and
applied before render-view creation.

Specifications: [Import](../../design/contracts/scene.md#import-adapter),
[scene persistence](../../design/contracts/scene.md#persistence-import-and-tools),
[scene tools](../../design/contracts/scene.md#imgui-and-prototype-utilities).

## Acceptance

- Build and run the existing application example on Windows and Linux; its
  README documents startup, bundled assets and controls.
- Use the editor to browse and inspect the scene, edit object and light
  properties, import a model, create each light type, and navigate the camera
  without GUI input moving it.
- Verify model materials and textures, studio environment lighting and
  background, and the documented `--save`/`--load` scene-file round-trip.

## Current implementation

`examples/application/` provides the accepted delivery. `ApplicationEditor`
collects UI actions and applies them to `Scene` before constructing each
`RenderView`. The example loads the fruit bowl, table and studio HDR assets;
its Inspector edits numeric transforms and scene components, and its Models
and Lights panels provide import and light creation. Camera navigation uses
the input-capture-aware `Panda::Tools` utility. `--save` writes the initial
scene before the viewer loop; the in-app edits are not saved automatically.
The README documents launch, controls, command-line options and asset
attribution.

## Verification

The Windows and WSL build, test and application-review evidence for this
existing target is recorded in [Scene tools and safe edits](scene-tools.md).
The maintainer accepted using this application as the Scene Composer delivery.

Learning: Trace an editor action from ImGui through `EditorActions` and the
Scene update to render-view creation.
