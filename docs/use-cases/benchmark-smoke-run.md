# Execute a controlled benchmark smoke run and save a report

## Goal and boundary

A developer runs the `smoke` profile of `panda-bench` and saves a controlled sample of Panda's public frame timings. The flow starts after command-line parsing and ends with a JSON report and process outcome. Exact options, supported profiles and commands are in the [benchmark README](../../benchmarks/README.md); this scenario describes the smoke run's measurement and failure boundaries.

The benchmark validates the run and drives its phases. Panda owns window/Engine creation and asynchronous frame timing. Each requested run uses a fresh backend and Engine.

## Main flow

1. **Validate and prepare the run.** The parser checks the request before output setup. The benchmark creates the output directory and log, then the backend creates a window and Engine with public frame sampling enabled. It uploads the fixed smoke meshes and prepares the view and light list before timing.
2. **Warm up.** The benchmark submits frames for the requested warmup interval, drains ready samples and discards them. The framebuffer extent and presented-frame status must remain stable.
3. **Measure.** The benchmark submits the same fixed view for the measurement interval and retains samples whose frame indices fall in that interval. It includes every valid measured frame.
4. **Finish and validate samples.** After the interval, the benchmark waits up to 30 seconds for the last submitted frame, drains the remaining samples and requires one paired sample for every measured submitted frame.
5. **Tear down and report.** The backend releases run resources, destroys the Engine before its borrowed window, and the benchmark writes requested/effective settings, samples, statistics and outcome to JSON.

```mermaid
sequenceDiagram
    participant D as Developer
    participant M as panda-bench
    participant R as SmokeRun
    participant B as Vulkan backend
    participant W as Window
    participant E as Engine
    participant P as PerformanceManager
    participant F as Report files
    D->>M: Step 1 - Start the smoke profile
    M->>F: Step 1 - Create output directory and open log
    loop Each requested run
        M->>R: Step 1 - Execute a fresh run
        R->>B: Step 1 - Create window, Engine and fixed workload
        B->>W: Create window
        B->>E: Create Engine with frame sampling enabled
        B->>E: Upload smoke meshes and prepare view before timing
        E-->>B: Ready resources and performance manager
        loop Warmup interval
            R->>B: Step 2 - Submit a stable frame
            B->>P: Drain and discard ready warmup samples
            B->>W: Process input and recheck extent
        end
        loop Measurement interval
            R->>B: Step 3 - Submit the fixed view
            B->>P: Step 3 - Retain samples in the measured frame range
            B->>W: Process input and recheck extent
        end
        R->>B: Step 4 - Wait for final completion and drain samples
        B->>E: Wait up to 30 seconds for the final frame
        B->>P: takeAvailableSamples()
        P-->>B: Ready samples
        B-->>R: Completion and sample results
        R->>R: Require one sample per measured submitted frame
        R->>B: Step 5 - Tear down run
        B->>E: Destroy Engine
        B->>W: Destroy borrowed window
    end
    M->>F: Step 5 - Write JSON report
    M-->>D: Print summary and return process status
```

## Notes

**Controlled workload.** The smoke profile uploads its fixed meshes before warmup and reuses a fixed view and light list. A resize, minimize, close request or frame that is not presented invalidates that run rather than mixing workloads.

**Measurement interval.** Warmup samples are discarded. Measurement samples are selected by frame index, and the final wait collects delayed GPU results after the measurement clock stops. The benchmark fails the run if the sample count differs from measured submitted frames.

**Timing meaning.** Each `FramePerformanceSample` pairs host wall time for Panda's frame call with GPU time between its timestamp markers. These intervals overlap and must not be added as sequential frame time; the [benchmark methodology](../development/benchmarking.md) defines their boundaries.

**Report and teardown.** A run failure still attempts a report if output setup succeeded. Every run tears down its Engine before releasing the borrowed window; no later run reuses a failed run's backend.

## Variants and errors

|                    | Point and condition | Response | Resulting state and next action |
|--------------------|---------------------|----------|---------------------------------|
| **Variant&nbsp;1** | Step 2: warmup duration is zero | Skip warmup and begin measurement | The first measured frame can include first-use renderer setup |
| **Error&nbsp;1** | Step 1: arguments, output directory or log setup are invalid | Return failure before a run starts | Correct the request or choose a writable output directory |
| **Error&nbsp;2** | Steps 1–3: window/Engine/workload setup fails, timestamp sampling is unavailable, or the framebuffer changes | Mark the run unsupported or invalid and tear down its owners | Inspect the outcome and retry with a supported stable display/device |
| **Error&nbsp;3** | Step 4: final completion wait fails or sample count is incomplete | Mark the run failed or invalid and tear down | Do not compare the incomplete sample set |
| **Error&nbsp;4** | Step 5: JSON report cannot be fully written | Return failure after the run | The log may exist, but a complete report is not guaranteed |

## Outcomes

**Complete.** Every requested run finishes with a paired sample for each measured submitted frame, the JSON report is written and the process returns success.

**Run failure.** The benchmark tears down the current run, records its outcome and stops later runs. It attempts to write the report if output setup succeeded.

**Output failure.** A report-write failure returns process failure; no complete report is promised.

## Related information

- [Panda benchmark README](../../benchmarks/README.md) is the owner of the current CLI, build commands and supported profiles.
- [Benchmark methodology](../development/benchmarking.md) defines timing boundaries and comparison requirements.
- [UC Collect paired CPU and GPU frame timings](collect-frame-timings.md) explains how the public manager buffers and exposes samples.
- [UC Render and present an application view](render-view.md) explains window frame outcomes and presentation recovery.
- [UC Shut down an Engine safely](shutdown-context.md) explains Engine draining before the borrowed window is released.
