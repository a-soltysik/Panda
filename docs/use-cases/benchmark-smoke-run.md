# Execute a controlled benchmark smoke run and save a report

## Goal and boundary

An application developer runs `panda-bench` to collect a short, repeatable sample
of Panda's public frame timings and save the run details. The flow starts with
command-line arguments and ends with a JSON report and process outcome. Only the
`smoke` profile is implemented; it uploads a floor, cube and sphere meshes before
warmup and measurement, then submits a fixed ten-draw colored scene and light list
through `WindowRenderer::beginFrame()` and `RenderFrame::render(view)`. It exercises the live mesh, lighting and
shadow paths, but is not a representative scene benchmark or performance baseline.

**The benchmark** validates settings, drives the timed phases and checks that the
sample set is complete. **Panda** owns window/Engine creation and asynchronous
frame timing. Each requested run creates and tears down its own window and Engine.

## Main flow

1. **Parse the request.** `parseArguments()` accepts the smoke profile, output
   directory, requested window size, total and shadowed light counts, presentation mode, MSAA sample count, warmup and
   measurement durations, and run count. Defaults are `smoke`, `results`, 1280 by
   720 pixels, 65 total and shadowed lights, FIFO presentation, 1 second warmup,
   3 seconds measurement and one run. `--present-mode` accepts `fifo`, `mailbox` or
   `immediate`; an unsupported mode fails during Engine creation. `--lights` accepts
   0 to 1000 and `--shadowed-lights` accepts 0 to `--lights`, defaulting to
   `min(--lights, 65)`. Positive light counts create one directional light and the
   remaining point lights; the first requested number of lights cast shadows. The
   directional map is 2048² and each
   point-light face is 256². The frame slot's 4096² atlas pages grow as layers in a
   sampled 2D-array image to fit all requested maps. It
   rejects other profiles, zero extents, warmup outside 0 to 3600 seconds,
   measurement outside 1 to 86400 seconds, and run counts outside 1 to 100 before
   creating output files.
2. **Prepare reporting.** `runBenchmark()` gathers code/build and host CPU metadata,
   creates the output directory and opens `panda-bench.log` as a logger sink. A
   setup error stops before any run starts.
3. **Initialize a run.** `SmokeRun` asks `VulkanSmokeRunBackend` to create a window
   at the requested size, then a `Engine` with validation disabled, frame
   sampling enabled, the requested presentation mode and
   `maxLights = max(defaultMaxLights, requested light count)`.
   `Engine::createWithSurface(surface, options)` returns Engine. The backend checks
   `Engine::getFeatures().performance` before borrowing the optional manager, then
   checks the framebuffer extent and reads the active mode from
   `WindowRenderer::getEffectivePresentationMode()` alongside the GPU, driver
   and Vulkan API information.
   For a nonzero extent, it creates
   plane, cube and sphere geometry and matching meshes, snapshots each through an
   `UploadBatch`, waits for upload completion and prepares one fixed camera, ten
   colored draws, the requested fixed light list and the requested MSAA sample count. A minimized initial
   framebuffer makes the run invalid.
4. **Warm up.** For the requested duration, `SmokeRun` checks that the window stays
   open and its nonzero framebuffer extent stays unchanged, submits a frame, drains
   available samples and discards them, then processes window input. Every frame
   must be `Presented` with a valid completion point; the adapter maps public
   `FrameResult::Status::Rendered` to its local `FrameStatus::Presented`. Warmup
   frames and their samples are excluded from measurement. A zero-second warmup skips this phase.
5. **Measure.** `SmokeRun` records the first measurement frame index, then repeats
   the same controlled frame loop for the requested measurement duration. It drains
   samples during the loop and keeps only samples whose frame indices fall in the
   measurement interval. This uses the public timing API described in
   [UC Collect paired CPU and GPU frame timings](collect-frame-timings.md).
6. **Finish and validate samples.** After the timed interval, the run records the
   end frame index, waits up to 30 seconds for the last submitted frame, drains the
   remaining ready samples and sorts them by frame index. It succeeds only when
   the number of retained samples equals the number of measured submitted frames.
7. **Tear down and report.** `SmokeRun::execute()` tears down the backend after
   success or failure; the Vulkan backend releases the view's mesh handle, destroys
   the `Engine`, then destroys its borrowed window. `runBenchmark()` appends the run
   result, stops further runs after a failure, writes requested settings and each
   run's effective presentation mode and sample count to the JSON report when output setup succeeded,
   and prints the summary and report/log paths when the report was written.

```mermaid
sequenceDiagram
    participant A as Application
    participant M as panda-bench
    participant S as SmokeRun
    participant B as Vulkan backend
    participant W as Window
    participant C as Engine
    participant E as EngineFeatures
    participant R as WindowRenderer
    participant RF as RenderFrame
    participant U as UploadBatch
    participant P as PerformanceManager
    participant F as Output files
    A ->> M: Step 1 - provide smoke settings and presentation mode
    M ->> F: Step 2 - create output directory and open log
    loop Each requested run
        M ->> S: Step 3 - execute one run
        S ->> B: Step 3 - initialize with options
        B ->> W: Create requested window
        B ->> C: Engine::createWithSurface(surface, options)
        C -->> B: Engine and selected device
        B ->> E: getFeatures().performance
        E -->> B: Timestamp support and sampling state
        B ->> W: Read framebuffer extent
        B ->> C: Borrow WindowRenderer
        B ->> R: getEffectivePresentationMode()
        R -->> B: Active swapchain mode
        B ->> P: Borrow active PerformanceManager
        B ->> B: Capture extent and environment
        opt Initial framebuffer extent is nonzero
            loop Plane, cube and sphere geometry
                B ->> C: createMeshFromGeometry(geometry)
                C -->> B: Mesh
                B ->> C: createUploadBatch()
                C -->> B: UploadBatch
                B ->> U: write(mesh, geometry)
                B ->> U: submit()
                U -->> B: Upload completion point
                B ->> C: wait(upload completion)
                C -->> B: Upload completed
            end
            B ->> B: Prepare fixed camera and ten colored draws
            opt Requested light count is positive
                B ->> B: Add directional and point lights, then mark the requested subset shadowed
            end
        end
        B -->> S: Step 3 - environment and prepared workload
        loop Until warmup duration ends
            S ->> B: Step 4 - verify window and submit frame
            B ->> R: beginFrame()
            R -->> B: RenderFrame
            B ->> RF: render(fixed colored scene and light list)
            RF -->> B: Presented frame and completion point
            S ->> P: Step 4 - drain and discard warmup samples
            S ->> W: Process events and recheck extent
        end
        loop Until measurement duration ends
            S ->> B: Step 5 - verify window and submit frame
            B ->> R: beginFrame()
            R -->> B: RenderFrame
            B ->> RF: render(fixed colored scene and light list)
            RF -->> B: Presented frame and completion point
            S ->> P: Step 5 - drain and retain measurement-range samples
            S ->> W: Process events and recheck extent
        end
        S ->> B: Step 6 - wait for last frame, then drain remaining samples
        B ->> C: wait(lastCompletion, 30 seconds)
        B ->> P: takeAvailableSamples()
        P -->> B: Ready samples
        B -->> S: Completion and sample results
        S ->> S: Check sample count against submitted frames
        S ->> B: Step 7 - teardown
        B ->> B: Release view's mesh handle
        B ->> C: Destroy Engine
        B ->> W: Destroy window
    end
    M ->> F: Step 7 - write JSON report
    M -->> A: Print summary and return process status
```

## Notes

**Controlled workload.** Every attempted warmup or measurement frame must return
`Presented`, and the framebuffer must remain at its initial nonzero extent. A
detected resize, minimize, close request or other frame status invalidates the run
rather than mixing different workloads. The smoke profile reuses uploaded shared
meshes, a fixed colored scene, a fixed light list and fixed `RenderView`; it does not
create geometry, lights or submit
uploads in the timed loop.
See [UC Render and present an application view](render-view.md) for the frame outcomes.

**Presentation pacing.** FIFO waits for vertical blanking and queues frames;
MAILBOX also waits for vertical blanking but replaces a pending frame with the
newest request; IMMEDIATE does not wait and may tear. CPU frame samples include
acquisition and presentation waits, so their duration depends on the selected mode.
GPU samples measure timestamped rendering work and exclude presentation waits.

**Measurement interval.** The benchmark drains samples throughout both phases so
Panda's buffered samples stay bounded. It discards warmup samples and selects
measurement samples by the half-open frame-index range from the first measured
submission to the end of the timed phase. The final wait and drain collect delayed
GPU results after the measurement clock stops. A missing or extra sample invalidates
the run; slow valid samples remain included.

The report's `measurementWallDurationNanoseconds` measures the phase loop, including
frame submission, sample polling and event processing. It is not the sum of the
per-frame `cpuFrameDuration` values.

**Report contents.** `panda-bench-smoke.json` records schema version 7, smoke
profile version 5 (`renderStaticColoredScene`), code revision, available environment
details, requested total and shadowed light counts, requested and effective extents,
requested and effective presentation modes, effective sample count,
startup/warmup/measurement/wait/drain/teardown durations,
submitted-frame counts, paired per-frame samples, per-run CPU/GPU
count/mean/p50/p95/p99/min/max statistics and the outcome. The console summary
prints startup and teardown duration, sample count and CPU/GPU p50 and p95. Engine
diagnostics go to `panda-bench.log`.
Unavailable optional environment values are omitted. The report remains JSON; the
current smoke executable does not provide the planned reference profiles or CSV
output. The [benchmarking specification](../development/benchmarking.md) defines
the measurement method and the requirements for future reference runs.

**Statistics.** For `N > 0` samples sorted as `d[1] ≤ … ≤ d[N]`, the mean is
`sum(d[i]) / N`. Each percentile uses nearest rank: `p = d[ceil(q × N)]`, with
one-based indexing and `q` equal to `0.50`, `0.95` or `0.99`. Thus p50 is the
lower middle sample when `N` is even. Minimum and maximum are `d[1]` and `d[N]`;
an empty sample set has no statistics summary.

## Variants and errors

|                    | Point and condition                                                                                                                                        | Response                                                                                                                         | Resulting state and next action                                                                                                     |
|--------------------|------------------------------------------------------------------------------------------------------------------------------------------------------------|----------------------------------------------------------------------------------------------------------------------------------|-------------------------------------------------------------------------------------------------------------------------------------|
| **Variant&nbsp;1** | Step 1: `--help` is requested                                                                                                                              | Print the available options and exit successfully                                                                                | No output directory, log or report is created                                                                                       |
| **Variant&nbsp;2** | Step 1: warmup is zero, or more than one run is requested                                                                                                  | Skip warmup, or execute runs sequentially with a fresh backend for each                                                          | A zero-warmup run may include first-use renderer setup in its first sample; each run retains its own sample set and report entry    |
| **Error&nbsp;1**   | Step 1: arguments are malformed, out of range or select an unimplemented profile                                                                           | Print the parser error and return `EXIT_FAILURE`                                                                                 | No benchmark run or report is started; correct the options and retry                                                                |
| **Error&nbsp;2**   | Step 2: output directory creation or log sink setup fails                                                                                                  | Report the setup error and return `EXIT_FAILURE`                                                                                 | No run starts and no JSON report is guaranteed; choose a writable output directory                                                  |
| **Error&nbsp;3**   | Step 3: window/Engine, scene mesh or upload setup fails, or the selected queue lacks timestamp support                                                     | Stop initialization; use [failed-run teardown](#failed-run-teardown); preserve `unsupported` or `failed` as the run outcome      | The benchmark still attempts to write a report if output setup succeeded; use a supported display/device or resolve the setup error |
| **Error&nbsp;4**   | Steps 3 through 5: the initial or later framebuffer is minimized, the window closes, its extent changes, or a frame is not presented                       | Mark the run `invalid` and stop its timed phases; use [failed-run teardown](#failed-run-teardown)                                | Inspect the reported reason and repeat under a stable display configuration                                                         |
| **Error&nbsp;5**   | Steps 4 through 6: a window/backend operation or sample retrieval fails, the final frame wait times out, or sample count differs from measured submissions | Stop with the returned error outcome, or mark it `invalid` for a count mismatch; use [failed-run teardown](#failed-run-teardown) | A report is attempted; fix the reported backend/query problem before comparing results                                              |
| **Error&nbsp;6**   | Step 7: report cannot be opened or fully written                                                                                                           | Print the report error and return `EXIT_FAILURE`                                                                                 | A complete JSON report is not guaranteed; use a writable destination and rerun                                                      |

### Failed-run teardown

Initialization or run failure can leave a window, a `Engine`, both, or neither
in the backend. `SmokeRun::execute()` always calls teardown after the run returns or
throws. Teardown releases the view's mesh handle before Engine shutdown; Engine
drains submitted upload and frame work before the backend releases the borrowed window.
See [UC Shut down an Engine safely](shutdown-context.md). The benchmark then records
the outcome and stops later runs.

```mermaid
sequenceDiagram
    participant M as Benchmark
    participant S as SmokeRun
    participant B as Vulkan backend
    participant C as Engine
    participant W as Window
    B -->> S: Initialization or run error
    S ->> B: Step 7 - teardown()
    B ->> B: Release view's mesh handle
    opt Engine was created
        B ->> C: Destroy Engine
    end
    opt Window was created
        B ->> W: Destroy window
    end
    B -->> S: Teardown completed
    S -->> M: Failure and teardown duration
    M ->> M: Record outcome and stop further runs
```

## Outcomes

**Complete.** All requested runs finish, every measured submitted frame has a
paired CPU/GPU sample, the JSON report is written and the process returns
`EXIT_SUCCESS`.

**Run failure.** The benchmark records `unsupported`, `invalid` or `failed` with a
message, tears down the current run and attempts to write the partial report. The
implemented smoke executable returns `EXIT_FAILURE` for these outcomes.

**Output failure.** A directory or log setup error stops the benchmark before the
run and report. A report-write error occurs after the run; the log may exist, but a
complete JSON report is not guaranteed. The process returns `EXIT_FAILURE`.

## Related information

- [Panda benchmark README](../../benchmarks/README.md) gives build commands and the
  smoke command line.
- [Automated benchmark specification](../development/benchmarking.md) defines
  timing boundaries, comparison rules and planned reference workloads.
- [UC Collect paired CPU and GPU frame timings](collect-frame-timings.md) explains
  how `PerformanceManager` buffers, pairs and exposes frame samples.
- [UC Render and present an application view](render-view.md) explains the public
  `Rendered`, skipped and recreation outcomes; the adapter maps `Rendered` to its
  local `Presented` result.
- [UC Shut down an Engine safely](shutdown-context.md) explains the drain performed
  when the benchmark tears down a run with submitted work.
- [Frame rendering and benchmark smoke test](../development/tasks/frame-rendering.md)
  records the task scope and acceptance criteria for public timing collection and
  the smoke profile.
