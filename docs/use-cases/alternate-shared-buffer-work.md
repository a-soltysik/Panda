# Alternate Vulkan and CUDA work on a shared buffer

## Goal and boundary

The application uses one shared buffer for a selected batch of CUDA simulation
steps and then renders from that same buffer. Vulkan releases the buffer, CUDA queues
the batch between a timeline wait and signal, and Vulkan reacquires it before the
particle vertex shader reads it. The application chooses the step count; Panda does
not schedule compute. Destroying the final shared-buffer owner synchronizes the CUDA
stream before releasing its imported resources.

**The application** chooses the work for each pass and serializes submissions for
this buffer. **Panda Core** queues Vulkan work and ownership transfers. **`Panda::Cuda`** orders the application's
callback on its session stream.

| Boundary          | Meaning                                                                        |
|-------------------|--------------------------------------------------------------------------------|
| Trigger and input | Application chooses zero, one or several simulation steps for a rendered frame |
| Successful end    | Vulkan has queued the particle vertex-shader read after the CUDA acquire       |
| Failure end       | The operation reports an error; the buffer state depends on the failing step   |
| Outside this flow | Creating/importing the buffer, simulation policy, GPU data proof               |

## Preconditions

1. **Shared buffer.** [UC Create and import an external buffer](create-external-buffer.md)
   has produced a live `SharedCudaBuffer`. The originating `Engine` outlives the
   buffer; the buffer retains its CUDA session, which may outlive Engine after the
   final shared-buffer owner is released.
2. **Initial state and ownership.** Vulkan has uploaded valid instance state and
   owns the buffer. The application serializes submissions for this buffer and uses
   the same Engine queue for uploads, releases, acquires and rendering.

## Main flow

1. **Choose the batch.** The application selects the number of simulation steps
   before rendering. Zero steps skips the CUDA handoff and renders the uploaded
   initial state; one or more steps proceed through this flow and enqueue that many
   kernels on the supplied CUDA stream.
2. **Release to CUDA.** The application calls
   `ExternalBufferManager::releaseToExternal`. Core queues the Vulkan ownership
   release and timeline signal, returning value `N` after earlier queue reads.
3. **Queue one CUDA batch.** The application calls
   `SharedCudaBuffer::submitWork(N, callback)`. CUDA waits for `N` on the session
   stream, then the callback queues all selected steps against the borrowed mapped
   device pointer. Panda queues one signal at `N+1` after the callback's stream work.
4. **Reacquire for Vulkan.** The application passes `N+1` to
   `ExternalBufferManager::acquireFromExternal`. Core queues the wait and Vulkan
   ownership acquire without waiting on the CPU.
5. **Render from the same buffer.** The application binds the shared `Buffer` as a
   read-only `ShaderBufferRange` on one `ProceduralDraw`. The particle vertex shader
   reads the same state. The renderer retains the binding through
   GPU completion. An image readback is only needed when the application requests
   an output image.

```mermaid
sequenceDiagram
    participant A as Application
    participant X as ExternalBufferManager
    participant V as Vulkan queue
    participant Q as SharedCudaBuffer
    participant R as CUDA Runtime
    participant F as OffscreenRenderer
    A ->> A: Step 1 - choose the step count
    A ->> X: Step 2 - releaseToExternal(Buffer)
    X -) V: Step 2 - enqueue release barrier and timeline signal N
    X -->> A: Step 2 - return N
    A ->> Q: Step 3 - submitWork(N, callback)
    Q -) R: Step 3 - enqueue wait for N on session stream
    Q ->> A: Step 3 - callback(stream, device pointer, size)
    loop Each selected simulation step
        A -) R: Step 3 - enqueue one kernel on the supplied stream
    end
    Q -) R: Step 3 - enqueue one signal N+1 after the batch
    Q -->> A: Step 3 - return N+1 and callback result
    A ->> X: Step 4 - acquireFromExternal(Buffer, N+1)
    X -) V: Step 4 - enqueue timeline wait and acquire barrier
    A ->> F: Step 5 - render particles from the shared buffer
    F -) V: Step 5 - retain and read the same storage range
```

## Notes

**Ordering.** A release follows earlier reads on the Engine queue. CUDA's wait and
signal order the whole callback on the session stream. Vertex-shader reads
follow the queued Vulkan acquire on the same Engine queue. These dependencies make
the GPU-produced state visible to both passes without a CPU copy or routine host
wait. When the selected count is zero, the application avoids the handoff entirely
and renders the CPU-uploaded initial state.

**Submission is not completion.** Each API call returning means its work was queued,
not finished. The callback's device pointer is borrowed and must not escape; its
CUDA operations must use the supplied stream.

**Timeline values require the semaphore.** `N` comes from a successful
`releaseToExternal`, which queues Vulkan's semaphore signal. Without an exported
semaphore that call returns `Unsupported` before submission, so there is no `N`.
Calling `submitWork` on a memory-only import also returns `Unsupported` at its CUDA
wait; the callback is not invoked. This API has no alternate synchronization path.

**Callback errors.** If the callback reports an enqueue error or throws,
`submitWork` still queues the timeline signal and returns the callback error
separately. Queue Vulkan reacquisition with the returned signal value before
handling that error. The example stops after reporting it, but the buffer has
returned to Vulkan ownership.

|                    | Point and condition                                                   | Response                                                              | Resulting state and next action                                                                    |
|--------------------|-----------------------------------------------------------------------|-----------------------------------------------------------------------|----------------------------------------------------------------------------------------------------|
| **Variant&nbsp;1** | Step 2: the buffer has no paired timeline semaphore                   | `releaseToExternal` returns `Unsupported` before submitting a release | No timeline value `N` exists; keep Vulkan ownership and use memory-sharing only                    |
| **Error&nbsp;1**   | Step 2: the buffer is invalid, ordinary, foreign, or already released | Return before submitting the release                                  | No release is submitted; correct the handle or ownership state before retrying                     |
| **Error&nbsp;2**   | Step 3: CUDA cannot enqueue its wait                                  | Return a CUDA error without invoking the callback or queuing a signal | The earlier Vulkan release remains submitted; no acquire value is available for automatic recovery |
| **Error&nbsp;3**   | Step 3: the callback reports an enqueue error or throws               | Return the callback error alongside the queued signal value           | Queue Step 4 before handling the callback error; already-enqueued work may have run                |
| **Error&nbsp;4**   | Step 3: CUDA cannot enqueue its signal                                | Return a CUDA error and fault this imported handoff                   | No successful signal value is available; the application has no automatic recovery path            |
| **Error&nbsp;5**   | Step 4: acquire uses an unexpected timeline value                     | Return `InvalidArgument` before submitting the acquire                | Keep the externally owned state; use the value returned by `submitWork`                            |

**Success.** Both render passes consume the selected batch's state. `submitWork`
reports enqueue success, not GPU completion; the renderer completion point identifies
when its retained shader resources can be reused or released.

**Failure.** Recovery depends on the failing step. In particular, a failed CUDA
wait or signal does not restore Vulkan ownership automatically.

## Related information

- [UC Create and import an external buffer](create-external-buffer.md) prepares the
  buffer and session required by this flow.
- [Compute and external-buffer contract](../design/contracts/compute.md) defines
  the callback and timeline-value rules.
- [Vulkan and external backend handoff task](../development/tasks/gpu-handoff.md)
  tracks synchronization proof still required for acceptance.
- [Selectable compute example](../../examples/compute/README.md) shows a windowed
  particle update through either backend.
- [Render and present an application view](render-view.md) explains how procedural
  draw resources are retained and used by the vertex shader.
