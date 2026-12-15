# First frame: a textured cube

`simple_scene` is the shortest path from Panda geometry to a presented frame. It
opens a window and shows one cube with a 2 by 2 sRGB texture, one directional
light and a fixed perspective camera. The four warm and cool texels make the
cube's UVs visible; the light separates its three visible faces.

The entry point creates the cube and texture, uploads both in one
`UploadBatch`, builds a `RenderView` and renders it with the same `Engine` for the
life of the window. The camera aspect ratio follows the framebuffer size. A
minimized window waits for input, and a resize racing with `beginFrame()` is
handled through `FrameResult::Status::Suspended`.

## Build and run

From the repository root:

Windows:

```powershell
cmake --preset msvc-development
cmake --build --preset msvc-development --target simple_scene --parallel
.\build-msvc-development\examples\simple_scene\simple_scene.exe
```

Linux:

```sh
cmake --preset gcc-development
cmake --build --preset gcc-development --target simple_scene --parallel
./build-gcc-development-Linux/examples/simple_scene/simple_scene
```

Close the window to exit.
