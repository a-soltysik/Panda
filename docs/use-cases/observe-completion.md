# Observe or wait for submitted GPU work

## Goal and boundary

After successful GPU work submission, an application uses its `CompletionPoint` to
check whether the GPU has finished or to wait for a bounded time. The point may
come from `UploadBatch::submit()` or from a submitted `FrameResult`. The flow starts
with that point and a live owning `Engine`, and ends when `SubmissionManager::poll()` or
`SubmissionManager::wait()` returns a completion state or error.

**SubmissionManager** validates the point and observes the Engine's shared
submission timeline. **The application** chooses whether to poll or wait and keeps
the owning Engine alive. GPU completion does not establish that a frame has
finished presenting or appeared on screen.

## Main flow

1. **Choose an observation.** The application passes the point to
   `SubmissionManager::poll()` for a nonblocking query or to `SubmissionManager::wait()` with a
   nonnegative timeout for an explicit wait.
2. **Check the submitted value.** `SubmissionManager` asks its `SubmissionQueue`
   to validate that the point belongs to this Engine and identifies committed
   work. Polling reads the timeline without waiting; waiting returns immediately
   if the value is already known complete, otherwise it waits up to the requested
   duration.
3. **Retire known-complete uploads.** After a successful query or wait,
   `SubmissionManager` calls `UploadManager::collectCompleted()`;
   [UC Reclaim completed upload packets](reclaim-completed-uploads.md)
   explains which owners this releases.
4. **Return the observation.** `poll()` returns `true` when the point is complete
   and `false` while it is pending. `wait()` returns `WaitStatus::Completed` or
   `WaitStatus::Timeout`.

```mermaid
sequenceDiagram
    participant A as Application
    participant S as SubmissionManager
    participant Q as SubmissionQueue
    participant U as UploadManager
    alt Nonblocking query
        A->>S: Step 1 - poll(point)
        S->>Q: Step 2 - validate point and read timeline
        Q-->>S: Complete
    else Bounded wait
        A->>S: Step 1 - wait(point, timeout)
        S->>Q: Step 2 - validate point and wait for value
        Q-->>S: Completed
    end
    opt Successful observation, including a pending or timed-out result
        S->>U: Step 3 - collectCompleted()
        Note over S,U: Step 3 - UC Reclaim completed upload packets
        U-->>S: Completed packets released through RAII
    end
    S-->>A: Step 4 - Result<bool> or Result<WaitStatus>
```

## Notes

**Shared timeline.** The Engine's `SubmissionQueue` owns a Vulkan timeline
semaphore, a GPU-updated integer counter. Each accepted queue submission signals
the next value, and a point is complete when the counter reaches or exceeds its
value. Upload and presentation submissions share this counter. WindowPresentation
completion is tracked separately, so this result does not mean a frame is
displayed. See the [completion-point contract](../design/contracts/resources.md#lifetime-is-not-synchronization).

**Token lifetime.** `CompletionPoint` is copyable but retains neither the Engine
nor resources. The owning Engine state must outlive its use, and moving an Engine
preserves its issued points.

**Upload ownership.** A successful `poll()` result includes `false`, and a
successful `wait()` result includes `Timeout`. `SubmissionManager` can still
release packets whose completion it already knows;
[UC Reclaim completed upload packets](reclaim-completed-uploads.md) defines that
boundary.

## Variants and errors

|                    | Point and condition                                                                              | Response                                            | Resulting state and next action                                                                                                  |
|--------------------|--------------------------------------------------------------------------------------------------|-----------------------------------------------------|----------------------------------------------------------------------------------------------------------------------------------|
| **Variant&nbsp;1** | Step 2: the timeline's completed value is less than the value in the submitted `CompletionPoint` | Return `false`                                      | The work may still be running; keep the point and poll again or wait                                                             |
| **Variant&nbsp;2** | Step 2: the wait deadline expires first                                                          | Return `WaitStatus::Timeout` as a successful result | The work may still be running; keep the point and poll or wait again                                                             |
| **Error&nbsp;1**   | Step 1 or 2: negative timeout, empty or foreign point                                             | Return `InvalidArgument`                            | No completion is established; use the owning live Engine and a valid point, or a nonnegative timeout                            |
| **Error&nbsp;2**   | Step 2: timeline query or wait reports a backend failure, including device loss                  | Return the backend error                            | This call establishes no new completion; pending upload owners remain retained, and general device-loss recovery is not promised |

## Outcomes

**Completed.** The point's submitted GPU work has finished. The result says nothing
about completion of presentation or display.

**Pending or timeout.** The point remains valid, but the GPU may still be using the
submitted work and its retained upload owners.

## Related information

- [UC Upload bytes into a buffer](upload-buffer.md) shows how a successful upload
  submission produces a `CompletionPoint`.
- [UC Reclaim completed upload packets](reclaim-completed-uploads.md) explains the
  staging, destination and command owners released after completion is observed.
- [Completion and presentation retirement](../design/contracts/resources.md#lifetime-is-not-synchronization)
  defines token identity, moving Engine and the `poll()`/`wait()` result contract.
- [Frame and window state](../design/contracts/resources.md#frame-and-window-state)
  explains why GPU completion and presentation completion are separate.
- [Allocation, uploads and resource lifetimes](../development/tasks/resource-lifetimes.md)
  records the implemented lifetime and completion scope.
