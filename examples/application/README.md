# Panda model viewer

`panda_example_app` is Panda's interactive Scene Composer example. Its window is titled **Panda - Model viewer**. Enabling `PANDA_BUILD_EXAMPLES` builds it with Engine, Tools, Window, Scene, Physics, Import and SceneFileIO; CUDA remains optional.

## Default scene and assets

Run `panda_example_app` to see a fruit bowl on a textured wooden table in a photography studio. The fruit bowl and table are imported through `Panda::Import`; their material textures and model origins can be stored in a scene document. A 4K HDR panorama supplies the studio background and image-based lighting. `Importer::loadEnvironment()` reads it from the example's configured asset root, prepares its skybox and lighting maps, then uploads them through the Engine resource API.

The fruit bowl is Vinish.Dev's [Fruit bowl](https://vinish.dev/free-3d-models/fruits), licensed under CC BY 4.0. The table is Poly Haven's Wooden Table model, distributed by [Innerscene](https://www.innerscene.com/tools/library/3d-parts/wooden-table-618f9900) under CC0. The environment is Sergej Majboroda's [Brown Photostudio 02](https://polyhaven.com/a/brown_photostudio_02), also licensed under CC0. Attribution records remain beside the source assets.

CMake copies the two models and HDR panorama to the build's `examples/application` directory. Run the viewer from that directory when using relative command-line paths or importing a model relative to the working directory. The built-in assets use the asset root configured by the example.

## Command-line options

Each option takes one path. Paths for `--save` and `--load` are interpreted as filesystem paths; `--import` requires a model path relative to the current working directory.

| Option | Effect |
| --- | --- |
| `--load PATH` | Load a scene document before opening the viewer. Cannot be combined with `--import`. |
| `--save PATH` | Save the initial Scene before the viewer loop starts. UI edits are not saved automatically. May be combined with `--load`. |
| `--import PATH` | Replace the default fruit bowl with a model beneath the current working directory. Cannot be combined with `--load`. |

Windows:

```powershell
.\panda_example_app.exe --save scene.json
.\panda_example_app.exe --load scene.json
.\panda_example_app.exe --import models/object.obj
```

Linux:

```sh
./panda_example_app --save scene.json
./panda_example_app --load scene.json
./panda_example_app --import models/object.obj
```

`--save` captures the initial Scene before the example applies its studio HDRI and opens the viewer. The application reapplies its studio HDRI after a scene is loaded. Before saving, keep imported models and their sidecars beneath the destination scene document's directory; the document stores references and does not copy asset files.

## In-app editor

The right-side **Editor** panel groups the Scene hierarchy, Inspector, camera controls, model import, light creation, debug visuals and application settings into collapsible sections. Its width adjusts to the window. Use the arrow in its title bar to collapse it to the **Editor** header or expand it again; the header stays anchored to the right side. An FPS overlay remains visible when the editor is collapsed.

The **Scene** section shows imported objects in an expandable hierarchy. Select an object to edit its transform, visibility, camera or light; mesh objects also show material controls in **Inspector**. Shared materials stay shared until **Make unique for this object** is selected. **Application settings** stages ambient fill, environment-lighting intensity and the screen-space AO toggle; use **Apply** or **Reset** to commit or discard the staged values.

Move the active camera with W/A/S/D and E/Q. Hold the right mouse button to look around. **Camera controls** changes movement speed and sensitivity, inverts vertical look, or binds different keys and a mouse button.

**Models** imports another model from a path relative to the working directory. **Lights** creates point, spot and directional lights at the chosen position. **Debug visuals** adds world-space points, wire spheres, vectors and 3D labels, and lists existing markers. They remain visible until **Clear markers** is used or the application closes. **Show light gizmos** and **Show active camera frustum** independently toggle those scene visuals; both start off. Point-light spheres and spot cones use one quarter of their actual range for a compact schematic display.

Debug markers, camera bindings and gizmo toggles are application state rather than Scene data and are not saved.

## Related use cases

- [UC Use the Panda model viewer](../../docs/use-cases/application-model-viewer.md) describes the high-level application flow.
- [UC Import and instantiate a static model](../../docs/use-cases/import-static-model.md) explains the import and Scene publication behavior.
- [UC Save and load a scene document](../../docs/use-cases/save-load-scene-document.md) describes the portable document boundary.
