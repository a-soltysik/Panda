# Automated benchmark specification

`panda-bench` is a standalone consumer of Panda's public rendering and performance APIs. Its current built-in profiles are `smoke`, `gpu-particles` and `reference-1080p-v1`. The [benchmark README](../../benchmarks/README.md) owns the CLI options, defaults, build instructions and run commands. Benchmark profiles do not establish product performance guarantees.

The benchmark target is enabled with `PANDA_BUILD_BENCHMARKS=ON` and requires the Engine, Tools and Window modules. It uses Vulkan rendering and public timestamp sampling; the executable has no built-in CUDA benchmark profile.

## Implemented profiles

- **`smoke`.** Uploads a floor, cube and sphere mesh before timing, then repeatedly submits the same fixed, colored ten-draw `RenderView`. It accepts a configurable light list and shadow subset. This is a short check of the public frame path, not a representative scene benchmark.
- **`gpu-particles`.** Uses the screen-space [vertex](../../benchmarks/shaders/gpu_particles/particle.vert) and [fragment](../../benchmarks/shaders/gpu_particles/particle.frag) shaders and one procedural draw. It supports 10,000, 100,000 or 1,000,000 instances, prepares buffers before warmup and reports the GPU frame samples for the selected size. It does not use the compute example's update kernel or the smoke profile's lights, meshes or shadows.
- **`reference-1080p-v1`.** Runs the fixed reference fixture at 1920 by 1080 with requested 4x MSAA and 8x anisotropy. It performs three independent runs, each with a five-second warmup and a 30-second measurement interval. Its fixture and settings are described under [reproducible reference profile](#reproducible-reference-profile).

The reference profile fixes workload and quality inputs. Compare runs only when their effective framebuffer, sample count, anisotropy, presentation mode, build configuration, device and driver are compatible. See the [benchmark README](../../benchmarks/README.md) for the commands and report paths.

## Public performance collection

`EngineFeatures` is available for every valid Engine, including a headless Engine. Frame performance sampling is disabled by default. Set `EngineOptions::enableFramePerformanceSampling` when creating an Engine, then inspect `EngineFeatures::performance`. It reports whether the selected graphics queue supports timestamp queries and whether sampling is active. Engine exposes a `PerformanceManager` only when sampling is active; its getter aborts otherwise. A queue without timestamp support leaves sampling inactive even when the option was requested.

`getLatestSample()` peeks at a copy of the highest-frame-index sample currently ready and leaves it buffered. `takeNextSample()` removes and returns the lowest-frame-index ready sample. `takeAvailableSamples()` removes all currently ready samples in frame-index order. These calls check query availability without waiting and may return no sample when results are not ready. Disabled or unsupported sampling has no manager. Long-running applications should drain samples regularly.

Each `FramePerformanceSample` pairs `cpuFrameDuration` and `gpuExecutionDuration` for the same submitted frame, in nanoseconds. The CPU value is host wall time from the start of Panda's frame call through submission and, for a windowed frame, the presentation call. It includes CPU-side waits and is elapsed time, not CPU execution time; it excludes application work outside Panda's call and display latency. GPU duration is measured between GPU timestamp markers and excludes CPU work and presentation latency. Query results become available after the associated GPU work completes.

For windowed frames, `cpuPresentDuration` records host time inside the queue presentation call; it does not measure when the image reaches the display. `cpuFrameSlotWaitDuration` and window acquisition/image-wait durations are subintervals of the CPU frame duration. They help explain host stalls and must not be added again to the full frame duration.

## Measurement rules

- Measure the complete Panda frame call for CPU wall time, including waits. Keep application simulation, tools, asset loading and pipeline warmup outside that interval unless a profile explicitly includes them.
- Use supported timestamp queries and asynchronous result collection for GPU time. Do not add a per-frame global wait to obtain timing data.
- Keep CPU wall time, GPU execution time and display latency distinct. CPU and GPU work can overlap; do not sum them as if they were sequential.
- Buffer samples in memory and write reports outside measured intervals. Keep every valid timed frame, including slow samples.
- A resize, minimize or quality change invalidates a controlled run. Record requested and effective settings so incompatible results are visible.
- Use an optimized Release build for performance comparisons. Debug and quality presets are functional checks; compare matching compiler and build settings.
- Collect baseline timings without external profilers or validation. Record built-in instrumentation settings and use separate diagnostic captures.

## Reference system and investigation targets

The named comparison system is an AMD Ryzen 5 7600, NVIDIA RTX 4070 Ti and 1920 by 1080 output. It describes one comparison environment, not minimum hardware support. A WSL run on Mesa llvmpipe is software rendering and is a different environment from a Windows RTX run; do not compare their timings directly.

| Metric | Initial investigation target |
| --- | ---: |
| Active CPU render preparation p95, excluding measured GPU/presentation waits | At most 1 ms |
| GPU rendering p95, including shadows and final image work | At most 4 ms |

These are provisional investigation targets, not pass/fail thresholds or product performance guarantees. Compare actual results with their effective quality settings and environment; do not lower quality silently to meet a target.

## Reports and comparisons

Each run writes a JSON report named `panda-bench-<profile>.json` and an Engine log named `panda-bench.log` beneath the selected output directory. Reports include the profile and code revision, available CPU/GPU/driver and build metadata, requested settings, effective render settings, per-run sample data and statistics, and the run outcome. The aggregate statistics are unavailable when nonempty runs use incompatible effective settings. Raw reports are evidence for their recorded configuration, not a portable performance guarantee.

Compare only the same profile and workload with matching source revision, compiler/build mode, device/driver class, effective extent and quality, presentation mode and instrumentation. Preserve per-run statistics; a pooled statistic alone can hide variation. Treat an absent optional environment field as unknown rather than inventing a value.

## Tools and questions

| Tool | Use it to answer |
| --- | --- |
| RenderDoc | Which draws, resources, attachments and shader values produce a frame? |
| Nsight Systems | Where do CPU/GPU frame time and queue waits occur? |
| Nsight Graphics | Which Vulkan rendering or shader work limits a selected frame? |

Choose a tool for a specific question, reproduce the case, inspect evidence, then validate an improvement with an unprofiled benchmark. A capture is diagnostic evidence, not a timing baseline.

## Reproducible reference profile

`reference-1080p-v1` generates an indexed grid with 101 by 51 vertices and 100 by 50 quads, for 10,000 triangles per mesh. It creates 100 entities at integer tile centers, for one million candidate camera triangles before frustum culling. Each entity has a distinct standard material; all use one generated 512-square sRGB checker texture with a mip chain. The camera is at `(0, 12, 16)` looking at the origin.

Lighting is one directional light with a 2048-square shadow map and 64 unshadowed point lights on a radius-seven ring. The profile requests 65 lights, four samples per pixel and 8x anisotropy. These are fixture values, not generated from driver timing. Test-only geometry avoids external model drift.

The profile warms up for five seconds and then measures submissions for 30 seconds in each of three runs. It retains all valid completed frame samples, records per-run and pooled statistics, and keeps requested and effective settings in the report. Compare only reports with matching effective settings and presentation mode.

The exact CLI and commands are maintained in the [benchmark README](../../benchmarks/README.md). Public sample boundaries and timestamp behavior are described in [Public performance collection](#public-performance-collection).

References: [Vulkan timestamp queries](https://docs.vulkan.org/spec/latest/chapters/queries.html), [RenderDoc](https://github.com/baldurk/renderdoc), [Nsight Systems](https://docs.nvidia.com/nsight-systems/UserGuide/index.html) and [Nsight Graphics](https://docs.nvidia.com/nsight-graphics/).
