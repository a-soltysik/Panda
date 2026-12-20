# Minimal frame

`minimal_frame` is the smallest windowed render in the examples. It creates a
window, creates an Engine that borrows its Vulkan surface, and renders an empty
`RenderView` with one selected background color until the window is closed.

The event loop keeps trying after a skipped or pending-recreation frame and waits
for an event while the surface is suspended. Presentation and window errors are
reported through Panda's result and fatal-diagnostic facilities. The example uses
no meshes, textures, uploads, shaders or scene library.

## Build and run

From the repository root:

Windows:

```powershell
cmake --preset msvc-development
cmake --build --preset msvc-development --target minimal_frame --parallel
.\build-msvc-development\examples\minimal_frame\minimal_frame.exe
```

Linux:

```sh
cmake --preset gcc-development
cmake --build --preset gcc-development --target minimal_frame --parallel
./build-gcc-development-Linux/examples/minimal_frame/minimal_frame
```
