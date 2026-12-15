# Panda benchmark

`panda-bench` measures Panda's public frame and performance APIs. Its supported profiles are:

| Profile | Workload |
| --- | --- |
| `smoke` | A fixed floor/cube/sphere scene with a configurable light and shadow workload; mesh uploads happen before timing. |
| `gpu-particles` | One procedural draw using the benchmark [vertex](shaders/gpu_particles/particle.vert) and [fragment](shaders/gpu_particles/particle.frag) shaders at 10,000, 100,000 or 1,000,000 instances. |
| `reference-1080p-v1` | A fixed 1920 by 1080 reference fixture with three 30-second measurements after five-second warmups. |

All profiles need a graphical display and a Vulkan 1.3 device with timestamp query support. Use an optimized Release build for performance comparisons and compare the effective settings and device/driver recorded in each report. The [benchmark methodology](../docs/development/benchmarking.md) defines sample boundaries and comparison requirements.

## Build

Enable `PANDA_BUILD_BENCHMARKS`; the target also requires Panda Engine, Tools and Window. The development presets provide those modules.

Windows (MSVC):

```powershell
cmake --preset msvc-development -DPANDA_BUILD_BENCHMARKS=ON
cmake --build --preset msvc-development --target panda-bench --parallel
```

Linux (GCC):

```sh
cmake --preset gcc-development -DPANDA_BUILD_BENCHMARKS=ON
cmake --build --preset gcc-development --target panda-bench --parallel
```

These presets produce Debug builds. Add `-DCMAKE_BUILD_TYPE=Release` when configuring for performance comparisons.

## Run

Run commands from the repository root. Ask the executable for its current option list, defaults and accepted values with `--help`:

```powershell
.uild-msvc-developmentenchmarks\panda-bench.exe --help
```

```sh
./build-gcc-development-Linux/benchmarks/panda-bench --help
```

A short smoke run using FIFO presentation:

```powershell
.uild-msvc-developmentenchmarks\panda-bench.exe --profile smoke --output results/smoke --width 1280 --height 720 --present-mode fifo --warmup-seconds 1 --measure-seconds 3 --runs 1
```

```sh
./build-gcc-development-Linux/benchmarks/panda-bench --profile smoke --output results/smoke --width 1280 --height 720 --present-mode fifo --warmup-seconds 1 --measure-seconds 3 --runs 1
```

The smoke profile defaults to 65 lights and `min(--lights, 65)` shadowed lights. `--lights` accepts 0 to 1000; `--shadowed-lights` accepts 0 to the total count. `--present-mode` accepts `fifo`, `mailbox` or `immediate` and fails if the requested mode is unsupported.

Run the fixed reference profile on its named comparison system:

```powershell
.uild-msvc-developmentenchmarks\panda-bench.exe --profile reference-1080p-v1 --output results/reference-1080p
```

```sh
./build-gcc-development-Linux/benchmarks/panda-bench --profile reference-1080p-v1 --output results/reference-1080p
```

Check the report's GPU and driver fields before comparing results. WSL may select Mesa llvmpipe software rendering; those results describe a different environment from a Windows RTX run and are not directly comparable.

If WSLg's Wayland backend cannot initialize while X11/Xwayland is available, unset `WAYLAND_DISPLAY` for the reference run:

```sh
env -u WAYLAND_DISPLAY ./build-gcc-development-Linux/benchmarks/panda-bench --profile reference-1080p-v1 --output results/reference-1080p
```

Run the particle profile at a selected supported size. Use a separate output directory for each report:

```powershell
.uild-msvc-developmentenchmarks\panda-bench.exe --profile gpu-particles --particle-count 100000 --output results/particles-100k
```

```sh
./build-gcc-development-Linux/benchmarks/panda-bench --profile gpu-particles --particle-count 100000 --output results/particles-100k
```

## Output

Each output directory receives `panda-bench-<profile>.json` and `panda-bench.log`. The JSON report records the profile, source revision, available environment data, requested and effective render settings, per-run samples and statistics, and the outcome. The console prints the run summary and output paths. Setup or run failures return a nonzero process status; a report is attempted when output setup succeeded.

For application-level sample collection, see [UC Collect paired CPU and GPU frame timings](../docs/use-cases/collect-frame-timings.md). For the benchmark's controlled smoke path, see [UC Execute a controlled benchmark smoke run](../docs/use-cases/benchmark-smoke-run.md).
