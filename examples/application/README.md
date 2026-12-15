# Panda - Scene Studio

`panda_example_app` is a small interactive scene editor built from Panda
modules. It starts with a fruit bowl on a wooden table in a photography studio,
with the Editor panel open beside the rendered scene. The panel contains the
hierarchy, inspector, camera controls, model import, light creation, debug
visuals and application settings.

CMake copies the fruit bowl, wooden table and Brown Photostudio HDR panorama
into `examples/application/assets` under the build directory. The bowl is
Vinish.Dev's [Fruit bowl](https://vinish.dev/free-3d-models/fruits), licensed
under CC BY 4.0. The table is Poly Haven's Wooden Table model, distributed by
[Innerscene](https://www.innerscene.com/tools/library/3d-parts/wooden-table-618f9900)
under CC0. The panorama is Sergej Majboroda's
[Brown Photostudio 02](https://polyhaven.com/a/brown_photostudio_02), also
licensed under CC0. Attribution records are kept next to each source asset.

## Try the editor

1. Select the fruit bowl or table in **Scene**, then change its base color,
   metallic or roughness values in **Inspector**. The scene updates live.
2. Select **Warm studio key** and adjust its direction or intensity in
   **Inspector**.
3. Use **Models** to import a static model from a path relative to the working
   directory. Import failures are shown in the editor.
4. Move the active camera with W/A/S/D and E/Q. Hold the right mouse button to
   look around; **Camera controls** lets you change speed, sensitivity and
   bindings.
5. To save and reload a scene, close the app and use `--save` and `--load` as
   described below.

## Build and run

From the repository root:

Windows:

```powershell
cmake --preset msvc-development
cmake --build --preset msvc-development --target panda_example_app --parallel
Push-Location .\build-msvc-development\examples\application
.\panda_example_app.exe
Pop-Location
```

Linux:

```sh
cmake --preset gcc-development
cmake --build --preset gcc-development --target panda_example_app --parallel
(cd build-gcc-development-Linux/examples/application && ./panda_example_app)
```

Run from the build directory when using relative command-line paths or importing
a model. Built-in assets use the path configured by CMake.

## Save, load and import

Each option takes one path. `--import` requires a model path relative to the
current working directory and cannot be combined with `--load`.

```powershell
.\panda_example_app.exe --save scene.json
.\panda_example_app.exe --load scene.json
.\panda_example_app.exe --import models/object.obj
```

```sh
./panda_example_app --save scene.json
./panda_example_app --load scene.json
./panda_example_app --import models/object.obj
```

`--save` records the loaded or initial Scene before the example applies its
studio HDRI and before the editor opens. The application adds its studio HDRI
after `--load`. Saving does not copy model files: keep imported models and their
sidecars beneath the destination scene document's directory so its references
remain portable. The current importer supports static models.

The editor, debug markers, camera bindings and navigation settings belong to the
application and are not Scene data, so they are not saved. See [the application
use case](../../docs/use-cases/application-model-viewer.md), [static model
import](../../docs/use-cases/import-static-model.md) and [scene document
round-trip](../../docs/use-cases/save-load-scene-document.md) for the module
boundaries and data contract.
