# Custom shaders: animated gyroid

`custom_shaders` opens a window with one cube carrying a smoothly animated,
turquoise-to-violet gyroid pattern. The shader creates the pattern in object
space, so its contours continue across cube edges. Panda creates the reflected
shader program once; the frame loop updates only the `params` uniform block.

The host layout is `GyroidParameters` in `main.cpp`: an aligned 16-byte block
with `elapsedSeconds` followed by padding. It matches the std140 `params` block
in `gyroid.frag`. The mesh uses Panda's standard reflected vertex inputs, while
the material selects the custom program and disables its shadow variant.

## Build and run

From the repository root:

Windows:

```powershell
cmake --preset msvc-development
cmake --build --preset msvc-development --target custom_shaders --parallel
.\build-msvc-development\examples\custom_shaders\custom_shaders.exe
```

Linux:

```sh
cmake --preset gcc-development
cmake --build --preset gcc-development --target custom_shaders --parallel
./build-gcc-development-Linux/examples/custom_shaders/custom_shaders
```

Close the window to exit.
