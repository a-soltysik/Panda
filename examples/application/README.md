# Panda example application

Enable `PANDA_BUILD_EXAMPLES` and build `panda_example_app`, Panda's interactive
scene-editing example. This also enables Engine, Tools, Window, Scene, Physics,
Import and SceneFileIO. CUDA remains a separate option.

Run `panda_example_app` without arguments to see a photoreal fruit bowl on a
textured wooden table in a warm photography studio. The fruit and table are
imported through `Panda::Import`; their material textures and model origins are
kept in the scene file. A 4K HDR panorama from Poly Haven supplies both the
studio background and image-based lighting. `Importer::loadEnvironment()` reads
the panorama from the application's asset root, prepares its skybox and lighting
maps, and uploads them through the engine resource API.

The fruit bowl is Vinish.Dev's [Fruit bowl](https://vinish.dev/free-3d-models/fruits),
licensed under CC BY 4.0. The table is Poly Haven's Wooden Table model,
distributed by [Innerscene](https://www.innerscene.com/tools/library/3d-parts/wooden-table-618f9900)
under CC0. The environment is Sergej Majboroda's [Brown Photostudio 02](https://polyhaven.com/a/brown_photostudio_02),
also licensed under CC0. Attribution records remain beside the source assets.

CMake copies only the two models and the HDR panorama beside the executable in
the build's `examples/application` directory. `ATTRIBUTION.txt` stays with the
source assets and is not copied into the build. Run the following commands from
that directory.

### Windows

```powershell
.\panda_example_app.exe --save scene.json
.\panda_example_app.exe --load scene.json
```

### Linux

```sh
./panda_example_app --save scene.json
./panda_example_app --load scene.json
```

Use `--import relative/model.obj` to replace the fruit bowl with another model
beneath the current directory. Keep the model and its companion files beneath
the scene directory when saving or moving a scene. `--load` restores the saved
objects and materials; this application reapplies its studio HDRI when rendering.

## In-app viewer

The right-side **Editor** panel groups the Scene hierarchy, Inspector, camera
controls, model import, light creation, debug visuals and application settings into
collapsible sections. Its width adjusts to the window. Use the arrow in its title
bar to collapse it to the **Editor** header or expand it again; the header stays
anchored to the right side of the window. A small FPS overlay remains visible when
the editor is collapsed.

The **Scene** section shows imported objects as an expandable hierarchy. Select an
object to edit its transform, visibility, camera or light; mesh objects also show
their material controls in **Inspector**. Shared materials stay shared until you
choose **Make unique for this object**. **Application settings** stages ambient
fill, environment-lighting intensity and the screen-space AO toggle; use **Apply**
or **Reset** to commit or discard the staged values.

Move the active camera with W/A/S/D, E/Q and hold the right mouse button to look.
Use **Camera controls** to change speed and sensitivity, invert vertical look or
bind different keys and a mouse button.

**Models** imports another model from a path relative to the application's working
directory. **Lights** creates point, spot and directional lights at the chosen position.
**Debug visuals** adds world-space points, wire spheres, vectors and 3D labels, and
lists the markers already created. They remain visible until **Clear markers** is
used or the application closes. The **Show light gizmos** and **Show active camera
frustum** checkboxes independently toggle those scene visuals; both start off.
Point-light spheres and spot cones use one quarter of their actual range for a
compact schematic display.

`--save` writes the initial scene before opening the viewer. Edits and debug markers
created in the UI are not saved automatically; debug markers, camera bindings and
gizmo toggles are application state rather than Scene data.

See [UC Save and load a scene document](../../docs/use-cases/save-load-scene-document.md).
