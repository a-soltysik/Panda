# Panda example application

`Panda::Example::App` is a normal multi-source application target in the root
build. Enable examples, Scene and Tools with `PANDA_BUILD_EXAMPLES=ON`,
`PANDA_BUILD_SCENE=ON` and `PANDA_BUILD_TOOLS=ON`; then build the
`panda_example_app` target. It uses Panda's `Scene` module and owns JSON,
application asset records and file access.

The code is split by responsibility: `main.cpp` enters `Application`,
`AssetSources` creates cube meshes and describes their origins, `SceneJson` maps the
document values with nlohmann/json, and `ScenePersistence` reads and writes
application files. The application document contains a Panda `SceneDocument`
plus the application's asset source records.

Run the app with no arguments to render a cube. `--save path.json` writes the
scene document before entering the render loop. `--load path.json` reconstructs
a scene previously written by this app. The application currently supports
the built-in cube mesh (`builtin/cube`).

The scene document stores generated object and document identity, scene-owned
material values, hierarchy, camera, and rendering settings. The application
document stores each numeric asset ID assigned by Scene and its source.
On load, the app creates the meshes, fills `SceneAssets` with their saved
IDs and new handles, then calls `Scene::fromDocument`.

See [UC Save and load a scene document](../../docs/use-cases/save-load-scene-document.md)
for the responsibility boundary and data flow.
