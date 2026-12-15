# UC Submit Vulkan compute work before rendering

## Goal and boundary

The application selects one Vulkan compute update per frame and submits it before rendering.
Panda records the application's Vulkan dispatches in one command buffer, orders that
submission before later rendering on the Engine queue, and retains referenced
resources through GPU completion. The application owns the algorithm, elapsed time
and workgroup counts. This flow does not cover shader authoring or CUDA handoff.

## Preconditions

1. The application has a live Engine, a compute program, and a `ComputeResources`
   snapshot containing the program's named storage-buffer bindings.

## Main flow

1. **Record the update.** The application calls
   `ComputeManager::submitWork` with the program, resources and a callback. The
   callback sets its push-constant bytes and calls `ComputeEncoder::dispatch` once.
2. **Submit the batch.** Panda records the dispatches and memory barriers into one
   command buffer, submits it to the Engine queue and returns a `CompletionPoint`.
   The program, descriptors and buffers remain retained until that point completes.
3. **Render the result.** The application submits a view that binds the same buffer
   to a vertex shader. The renderer submits later on the Engine queue; the compute
   writes are made visible before the shader reads.

```mermaid
sequenceDiagram
    participant A as Application
    participant M as ComputeManager
    participant Q as Engine queue
    participant R as Renderer
    A->>M: Step 1 - submitWork(program, resources, callback)
    M->>A: Step 1 - invoke callback(ComputeEncoder)
    A->>A: Step 1 - setPushConstants(deltaSeconds)
    A->>A: Step 1 - dispatch once
    M-)Q: Step 2 - submit command buffer with dispatch and barriers
    M-->>A: Step 2 - return CompletionPoint
    A->>R: Step 3 - render with the same storage buffer
    R-)Q: Step 3 - submit vertex shader reads after compute
```

## Variants and errors

|                    | Point and condition                                           | Response                                                     | Resulting state and next action                                      |
|--------------------|---------------------------------------------------------------|--------------------------------------------------------------|----------------------------------------------------------------------|
| **Variant&nbsp;1** | Step 1: the application selects zero dispatches               | The empty batch returns `InvalidArgument`                    | No compute submission was queued; render the unchanged buffer         |
| **Error&nbsp;1**   | Step 1: a binding is missing, foreign, or outside its buffer  | Return `InvalidArgument` before invoking the callback        | No compute submission was queued; correct the resource snapshot       |
| **Error&nbsp;2**   | Step 1: callback returns an error or dispatch counts are bad  | Discard the unsubmitted command buffer and return the error  | No compute submission was queued; correct the callback and retry      |
| **Error&nbsp;3**   | Step 2: command recording or queue submission fails           | Return the backend error                                     | No completion point is published; handle the failure before rendering |

## Notes

**Dispatch sizing.** `dispatch(x, y, z)` receives workgroup counts for that Vulkan
command. The shader declares the number of invocations in each workgroup. These
values stay in the Vulkan-facing callback; Panda does not infer a workload from the
buffer or select application policy.

**Ordering and completion.** The shared Engine queue orders compute before later
render submissions, while explicit memory barriers expose shader writes to later
shader accesses. Returning a `CompletionPoint` means the submission was accepted;
GPU completion can be observed through `SubmissionManager::poll` or `wait`.

**Per-update values.** One reflected push-constant block can carry values such as
elapsed frame time. Its byte size must match the shader block, and it must be set
before dispatch.

## Related information

- [Compute and external buffers](../design/contracts/compute.md) describes compute
  resource ownership and CUDA interop.
- [UC Alternate Vulkan and CUDA work on a shared buffer](alternate-shared-buffer-work.md)
  follows the separate external-memory handoff.
- The [compute example](../../examples/compute/README.md) shows both paths on the same
  scene and storage buffer.
