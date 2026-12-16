# Offscreen rendering: one PNG

`offscreen_rendering` renders a small product-style poster without creating a
window. It draws three colored spheres on a light plane from a fixed camera with
one directional light and shadows. A successful run writes one 960 by 640
`offscreen.png` and prints its path and size.

The main path creates an `Engine`, uploads one sphere mesh and one plane mesh in
one `UploadBatch`, then calls `beginFrame(target)`, `render(view)`,
`beginReadback(target, completion)`, waits on its completion point, calls
`ReadbackRequest::tryRead()` and writes the PNG. The target uses Panda's default
RGBA8 sRGB format. This example needs a Vulkan device but no display server.

## Build and run

From the repository root:

Windows:

```powershell
cmake --preset msvc-development
cmake --build --preset msvc-development --target offscreen_rendering --parallel
Push-Location .\build-msvc-development\examples\offscreen_rendering
.\offscreen_rendering.exe
Pop-Location
```

Linux:

```sh
cmake --preset gcc-development
cmake --build --preset gcc-development --target offscreen_rendering --parallel
(cd build-gcc-development-Linux/examples/offscreen_rendering && ./offscreen_rendering)
```
