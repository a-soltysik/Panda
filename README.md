# Panda

[![Quality](https://github.com/a-soltysik/Panda/actions/workflows/quality.yml/badge.svg?branch=master)](https://github.com/a-soltysik/Panda/actions/workflows/quality.yml)
[![Coverage](https://codecov.io/gh/a-soltysik/Panda/branch/master/graph/badge.svg)](https://codecov.io/gh/a-soltysik/Panda)

Panda is a source-first C++23 Vulkan engine for applications that compose their
render views and control their compute schedule. Its modules support interactive
scenes, custom rendering, and visualization of application-owned workloads.

## Library targets

| Target                | What it provides                                        | Selection                                    |
|-----------------------|---------------------------------------------------------|----------------------------------------------|
| `Panda::Panda`        | Vulkan engine, mesh data, shape generators and CPU math | `PANDA_BUILD_ENGINE`                         |
| `Panda::Scene`        | Scene objects and render-view preparation               | `PANDA_BUILD_SCENE`                          |
| `Panda::Tools`        | Camera navigation, debug drawing and image file writing | `PANDA_BUILD_TOOLS`                          |
| `Panda::Window`       | Optional GLFW-backed window wrapper                     | `PANDA_BUILD_WINDOW`                         |
| `Panda::Import`       | Static model and environment import                     | `PANDA_BUILD_IMPORT`                         |
| `Panda::SceneFileIO`  | Save and load portable scene documents                  | `PANDA_BUILD_SCENE_FILE_IO`                  |
| `Panda::Physics`      | CPU physics worlds and fixed-step simulation            | `PANDA_BUILD_PHYSICS`                        |
| `Panda::PhysicsScene` | Bind physics bodies to Scene entities                   | Requires `Panda::Physics` and `Panda::Scene` |
| `Panda::Cuda`         | CUDA device matching, buffer import and GPU handoff     | `PANDA_BUILD_CUDA`                           |
| `Panda::All`          | Interface target for each enabled production library    | No separate option                           |

Browse the [capability catalog](docs/features.md), [examples](examples/README.md),
[use cases](docs/use-cases/README.md), or the [documentation index](docs/README.md).

## Quick start

The development presets build the direct rendering example. See the
[package and toolchain guide](docs/design/package-and-toolchain.md) for
prerequisites and the [Simple scene example](examples/simple_scene/README.md) for
other setup options.

### Windows

```powershell
cmake --preset msvc-development
cmake --build --preset msvc-development --target simple_scene --parallel
.\build-msvc-development\examples\simple_scene\simple_scene.exe
```

### Linux

```sh
cmake --preset gcc-development
cmake --build --preset gcc-development --target simple_scene --parallel
./build-gcc-development-Linux/examples/simple_scene/simple_scene
```
