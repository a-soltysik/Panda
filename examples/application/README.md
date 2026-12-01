# Panda example application

Enable `PANDA_BUILD_EXAMPLES` and build `panda_example_app`. This also enables the
engine, tools, scene, importer and scene file I/O libraries.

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

See [UC Save and load a scene document](../../docs/use-cases/save-load-scene-document.md).
