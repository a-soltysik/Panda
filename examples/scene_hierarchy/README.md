# Scene hierarchy: a kinetic sculpture

`scene_hierarchy` animates two colored arms and their end markers around a
shared center. The upper arm rotates around the root. The lower arm has its own
local rotation, while its tip keeps the same distance from its parent as the
whole assembly moves.

The hierarchy is:

```text
Sculpture root
|-- Hub (scaled mesh)
`-- Upper arm (unscaled pivot)
    |-- Upper beam (scaled mesh)
    `-- Joint (unscaled pivot)
        |-- Lower beam (scaled mesh)
        `-- Tip (scaled mesh)
```

`createHierarchy()` writes each parent-child relation next to the created
entity. The root, upper arm and joint stay unscaled pivots; scaled mesh children
therefore do not move the next pivot. The joint also holds the lower arm's local
rotation, and the leaf tip carries its own mesh. `animate()` changes only the
two arm rotations with
`Scene::setLocalTransform()`. `Scene::createRenderView()` then combines those
local transforms into the world transforms used for drawing. The camera and a
single directional light are Scene entities; the example has no UI or external
assets.

This example keeps its window loop explicit so the scene graph stays beside the
animation and the reader can see both suspension paths. It waits before frame
work when the window is minimized, and waits again if rendering becomes
suspended after the extent query. After either wait it resets the stopwatch, so
the sculpture resumes from its last displayed phase. The [Simple scene](../simple_scene/README.md)
uses `Window::runLoop()` for the shorter version of the same window lifecycle.

## Build and run

From the repository root:

Windows:

```powershell
cmake --preset msvc-development
cmake --build --preset msvc-development --target scene_hierarchy --parallel
.\build-msvc-development\examples\scene_hierarchy\scene_hierarchy.exe
```

Linux:

```sh
cmake --preset gcc-development
cmake --build --preset gcc-development --target scene_hierarchy --parallel
./build-gcc-development-Linux/examples/scene_hierarchy/scene_hierarchy
```

Close the window to exit. See [render Scene transforms](../../docs/use-cases/render-scene-transforms.md)
for the hierarchy and snapshot behavior.
