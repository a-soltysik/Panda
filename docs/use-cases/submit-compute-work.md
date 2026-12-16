# Submit Vulkan compute work before rendering

## Goal and boundary

An application records one Vulkan compute update and submits it before rendering.
Panda retains the program and buffers through GPU completion. The application owns
the algorithm, elapsed time, workgroup counts and the point in its update loop when
compute and rendering are requested. This flow does not cover shader authoring or
CUDA handoff.

## Preconditions

1. The application has a live Engine, a compute program, and a `ComputeResources`
   snapshot containing the program's named storage-buffer bindings.

## Main flow

1. **Create a batch.** The application calls
   `ComputeManager::createBatch(program, resources)`. Panda validates the program
   and bindings, captures the program version and returns a move-only
   `ComputeBatch` that borrows the Engine.
2. **Record CPU commands.** The application calls `setPushConstants()` when the
   program declares a push-constant block, then calls `dispatch(x, y, z)` for each
   selected workload. Push-constant bytes are copied into the batch; dispatch
   counts are checked against the selected device limits. These calls do not create
   or record a Vulkan command buffer.
3. **Submit the batch.** `ComputeBatch::submit()` requires at least one dispatch.
   Panda creates a command buffer, records the dispatches and memory barriers, and
   submits it on the Engine's serialized graphics/compute queue. Success returns a
   `CompletionPoint` and consumes the batch. A failure before queue acceptance
   returns no point and leaves its CPU commands available for retry.
4. **Render the result.** The application submits a view that binds the same buffer
   to a vertex shader. The renderer submits later on the Engine queue; the compute
   writes are made visible before the shader reads.

```mermaid
sequenceDiagram
    participant A as Application
    participant M as ComputeManager
    participant B as ComputeBatch
    participant Q as Engine queue
    participant R as Renderer
    A->>M: Step 1 - createBatch(program, resources)
    M-->>A: Step 1 - ComputeBatch
    A->>B: Step 2 - setPushConstants(deltaSeconds)
    A->>B: Step 2 - dispatch(workgroup counts)
    A->>B: Step 3 - submit()
    B->>M: Step 3 - create and record command buffer
    M-)Q: Step 3 - submit dispatches and barriers
    Q-->>M: Accepted submission
    M-->>A: Step 3 - CompletionPoint, batch consumed
    A->>R: Step 4 - render with the same storage buffer
    R-)Q: Step 4 - submit vertex shader reads after compute
```

## Variants and errors

| Condition | Response | Resulting state and next action |
|-----------|----------|---------------------------------|
| The program or a binding is invalid, foreign, or outside its buffer | `createBatch()` returns `InvalidArgument` | No batch is created; correct the program or resource snapshot |
| The batch has no dispatches when submitted | `submit()` returns `InvalidArgument` | No GPU work is submitted; record commands or destroy the batch |
| Push-constant bytes do not match the program, or a dispatch count is invalid | The recording call returns a validation error | No invalid command is appended; correct the value and continue recording |
| Command recording or queue submission fails | Return the backend error without a completion point | The batch retains its CPU commands and can be retried if the error permits |

## Notes

**Dispatch sizing.** `dispatch(x, y, z)` receives workgroup counts for one Vulkan
command. The shader declares the number of invocations in each workgroup. Panda
does not infer workload from the buffer or select application policy.

**Ordering and completion.** The shared Engine queue orders compute before later
render submissions, while explicit memory barriers expose shader writes to later
shader accesses. Returning a `CompletionPoint` means the submission was accepted;
GPU completion can be observed through `SubmissionManager::pollCompletion()` or
`waitCompletion()`.

**Ownership.** The batch borrows its Engine and retains its program version and
resource handles. Destroying it before successful submission discards the CPU
commands without submitting work. Destroy the batch before its Engine; Engine
destruction with a live compute batch is fatal. After submission, Engine retains
the native command resources and buffers until completion.

## Related information

- [Compute and external buffers](../design/contracts/compute.md) describes compute
  resource ownership and CUDA interop.
- [UC Alternate Vulkan and CUDA work on a shared buffer](alternate-shared-buffer-work.md)
  follows the separate external-memory handoff.
- The [compute example](../../examples/compute/README.md) shows both paths on the same
  scene and storage buffer.
