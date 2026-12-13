# Custom shader shadows

This headless example shows one custom-shader mesh casting a directional shadow
onto a floor using Panda's built-in Lit material. The custom program supplies
camera and shadow shader stages; the shadow fragment stage writes depth.
The rendered image is saved as `custom_shader_shadows.png` in the working
directory.

## Windows

```powershell
cmake --preset msvc-development
cmake --build --preset msvc-development --target custom_shader_shadows --parallel
.\build-msvc-development\examples\custom_shader_shadows\custom_shader_shadows.exe
```

## Linux

```sh
cmake --preset gcc-development
cmake --build --preset gcc-development --target custom_shader_shadows --parallel
./build-gcc-development-Linux/examples/custom_shader_shadows/custom_shader_shadows
```
