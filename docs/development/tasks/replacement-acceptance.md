# Benchmarks and replacement acceptance

Order, dependencies and status: [plan](../PLAN.md).

## Scope

Finish reproducible reference profiles and reports, documentation and external consumer round-trips; collect cross-platform
evidence for maintainer acceptance.

Non-goal: No unmeasured performance guarantee or automatic legacy removal.

Interface: panda-bench profile CLI and a direct JSON report format that remains in development.

Paths: `benchmarks/`, `examples/`, `docs/`, `tests/` and directly affected documentation.
Specifications: [Benchmarks](../benchmarking.md), [quality](../quality.md), [learning](../learning.md).

Collect results per supported environment and subsystem. Resolve missing evidence
before requesting replacement acceptance.

## Acceptance

- Collect three-run baseline reports, visual, interop and physics evidence,
  and ordinary and unity build results. Record skips and environment.
- Verify the documented model import, scene editing, camera navigation and
  scene-file startup round-trip in the accepted
  [Scene Composer example](scene-composer-example.md).
- Verify graphics, asset import and scene tools in the accepted Scene Composer;
  verify Vulkan compute separately in `compute_backend_demo`.

Learning: Reproduce one baseline and explain one measured bottleneck.

## Current evidence

Implemented `reference-1080p-v1` with fixed 1920x1080 output, 4x MSAA, 8x
anisotropy, 65 lights, one shadowed light, five-second warmup and three 30-second
runs. The generated grid has 10,000 indexed triangles and the scene uses 100
material draws with one shared checker texture. Reports now store direct profile
names without schema or profile-version fields, per-frame CPU wait intervals, GPU
shadow and remaining-render intervals, pooled statistics, and a null aggregate
when effective run settings differ. `panda::Stopwatch` lives in Core and exposes
`elapsedAs<Duration>()` for explicit duration conversion.

Windows Release (`msvc-development`, unity disabled), Ryzen 5 7600 and RTX 4070 Ti,
NVIDIA 617.14, 1920x1080 FIFO, four samples, validation/profiler off: three runs
completed with 12,964 samples. With the GPU at 0–3% before the run, pooled GPU p95
was 2.944 ms (shadow 0.272 ms, camera/output 2.674 ms); estimated CPU time after
the four measured waits p95 was 0.191 ms, while full CPU frame p95 was 7.088 ms.
Per-run GPU p95 was 2.936, 2.956 and 2.946 ms; CPU p95 was 7.020, 7.151 and
7.239 ms.

Windows Release unity (`msvc-unity`), same hardware and settings: three runs
completed with 12,962 samples. Pooled GPU p95 was 2.943 ms (shadow 0.269 ms,
camera/output 2.675 ms); estimated CPU time after measured waits p95 was 0.192 ms,
and full CPU frame p95 was 7.057 ms. Per-run GPU p95 was 2.949, 2.946 and 2.936 ms;
CPU p95 was 7.030, 7.286 and 7.026 ms. The two Release builds produced matching
results within these runs' variation. `nvidia-smi` showed 0–3% GPU use before and
after each run and 22–63% while the benchmark rendered; both builds included the
benchmark and examples.

WSL Ubuntu GCC (`gcc-unity`) also built the example graph, including
`panda_example_app` and `compute_backend_demo`. The WSL performance sample uses
the non-unity `gcc-fast` build and llvmpipe; no WSL unity performance comparison
was recorded.

WSL2 Debug (`gcc-fast`, Mesa llvmpipe, X11/Xwayland), same fixture and settings:
three runs completed with 42 samples each. Pooled GPU p95 was 754.5 ms. This confirms
the Linux render path and report, but software Vulkan is not comparable to the
reference GPU.
GLFW's Wayland initialization crashes when WSL exposes a compositor without a seat;
the benchmark succeeds when run with `WAYLAND_DISPLAY` unset and X11/Xwayland
available.

Validation: Windows and WSL `*-fast` configure/build/full CTest passed after the
profile and scene round-trip fixes (881 tests each; Windows skipped 5 unavailable
file/memory cases, WSL skipped 8 including CUDA and noncoherent-memory cases). The
Windows full CTest and focused WSL reference benchmark system test both rendered the
fixture. `Scene Composer` imported `wooden-table.glb`, saved the scene
and loaded it again successfully; a system regression test covers repeated imported
asset sources. `ComputeRenderingSystem.MakesStorageWritesVisibleToCameraShadersAndCpuReadback`
passed on both platforms. Windows CUDA external-buffer handoff passed; WSL skipped
the eight CUDA/noncoherent prerequisites. Existing physics visual evidence remains
in [Prototype physics](prototype-physics.md), and prior accepted editor evidence in
[Scene tools](scene-tools.md) and [Scene Composer](scene-composer-example.md).
The separate Windows `compute_backend_demo --backend vulkan` process stayed active
through a ten-second runtime check.

Nsight Systems 2026.3.2 captured the reference run with the GPU idle before it.
Its Vulkan API summary attributed 94.0% of Vulkan API-call time to
`vkWaitSemaphores` (13,620 calls, median 6.614 ms); `vkQueueSubmit2` median was
0.020 ms. This identifies CPU synchronization waiting as the dominant measured
frame-path cost, not GPU execution time.

Visual review evidence for the unchanged Scene Composer and compute demo is in
their accepted task cards; physics visuals are in [Prototype physics](prototype-physics.md).
RenderDoc capture `.cache/aaa.rdc` was collected for the reference benchmark. Its
embedded thumbnail, extracted with `renderdoccmd thumb`, shows the expected
checker-grid scene. The capture remains local and is not part of the repository.
The Vulkan test and offscreen image-readback checks passed as well.

The docs checker passed 96 Markdown files; Mermaid check passed 49 diagrams in
106 files.
