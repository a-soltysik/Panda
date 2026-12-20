# Panda

[![Quality](https://github.com/a-soltysik/Panda/actions/workflows/quality.yml/badge.svg?branch=master)](https://github.com/a-soltysik/Panda/actions/workflows/quality.yml)
[![Coverage](https://codecov.io/gh/a-soltysik/Panda/branch/master/graph/badge.svg)](https://codecov.io/gh/a-soltysik/Panda)

Panda is a source-first C++23 Vulkan engine for applications that compose their
render views and control their compute schedule. Its modules support interactive
scenes, custom rendering, and visualization of application-owned workloads.

Browse the [capability catalog](docs/features.md), [examples](examples/README.md),
[use cases](docs/use-cases/README.md), or the [documentation index](docs/README.md).

## Quick start

The commands below build the smallest windowed rendering example from the source
checkout. For your own CMake application, the
[package and toolchain guide](docs/design/package-and-toolchain.md) shows both
`add_subdirectory` and CPM consumption. Continue with the more comprehensive
[First frame example](examples/simple_scene/README.md) to add geometry and uploads.

### Windows

```powershell
cmake --preset msvc-development
cmake --build --preset msvc-development --target minimal_frame --parallel
.\build-msvc-development\examples\minimal_frame\minimal_frame.exe
```

### Linux

```sh
cmake --preset gcc-development
cmake --build --preset gcc-development --target minimal_frame --parallel
./build-gcc-development-Linux/examples/minimal_frame/minimal_frame
```
