# Recover a window frame

## Goal and boundary

Window-frame cleanup has two distinct entry states. Before normal GPU submission,
Panda must consume the acquired image's binary acquire semaphore and release the
unused image. After a successful GPU submission, a present request that was not
enqueued has a different semaphore and completion state. These flows share
swapchain drain rules, but not their cleanup submission or semaphore retirement.

## Before GPU submission

This path starts after image acquisition when command recording or image
presentation-fence handling prevents the normal frame submission.

1. **Consume the acquire semaphore.** `WindowPresentation::abortAcquire()` submits
   an empty operation that waits on the slot's acquire semaphore and signals the
   Engine timeline. If queue submission succeeds, Panda retains the acquired
   image index and committed cleanup value.
2. **Wait for cleanup work.** `WindowPresentation` waits for that timeline value
   before releasing the image. If the wait fails, the pending recovery remains
   for `drain()`.
3. **Release the unused image.** Panda calls the enabled swapchain-maintenance
   release operation and clears pending recovery only after Vulkan confirms it.

```mermaid
sequenceDiagram
    participant P as WindowPresentation
    participant Q as SubmissionQueue
    participant E as FrameExecution
    participant V as Vulkan
    Note over P: Image acquired and normal frame submission did not happen
    P->>Q: Step 1 - empty submit waits on acquire semaphore
    Q->>V: Submit cleanup and signal Engine timeline
    V-->>Q: Accepted cleanup value
    Q-->>P: Committed timeline value
    P->>E: Retain slot completion without publishing frame state
    P->>Q: Step 2 - wait for committed cleanup value
    Q->>V: Host waits for timeline completion
    V-->>Q: Cleanup work completed
    P->>V: Step 3 - release unused acquired image
    V-->>P: Release result
    P-->>P: Clear pending recovery after confirmed release
```

|                  | Point and condition | Response | Resulting state and next action |
|------------------|---------------------|----------|---------------------------------|
| **Error&nbsp;1** | Step 1: cleanup submission is rejected | Return the submit error and fault presentation | The acquire wait was not committed; drain cannot claim that the image is retired |
| **Error&nbsp;2** | Step 2: committed cleanup wait times out or fails | Return the wait error and retain pending recovery | A later drain can wait for the committed work and continue cleanup |
| **Error&nbsp;3** | Step 3: image release returns an error | Return the release error and fault presentation | Release is unconfirmed; drain must not repeat it or claim the generation is safe |
| **Error&nbsp;4** | Step 1: device is lost | Return the Vulkan error and fault presentation | No cleanup submission is retried on a lost device |

## After GPU submission

This path starts after the frame submission succeeds and a present error occurs
for which Vulkan did not enqueue a presentation request.

1. **Retire the producer.** `WindowPresentation::recoverPresentFailure()` keeps
   the image index and submitted completion value, then waits for the GPU producer
   to complete.
2. **Replace the unconsumed signal semaphore.** Since no present request waited
   on the signaled render-finished semaphore, Panda creates a replacement only
   after the producer completes.
3. **Release the image and request recreation.** Panda releases the acquired
   image through swapchain maintenance and marks recreation pending. The accepted
   GPU submission remains available in `FrameResult::submission`, and the present
   or cleanup error is stored in `FrameResult::presentation`; the outer
   `Result<FrameResult>` succeeds.

```mermaid
sequenceDiagram
    participant A as Application
    participant P as WindowPresentation
    participant Q as SubmissionQueue
    participant V as Vulkan
    Note over P: Frame submission was accepted and present request was not enqueued
    V-->>P: Non-enqueued present error
    P->>P: Retain image index and cleanup action
    P->>Q: Step 1 - wait for submitted completion value
    Q->>V: Host waits for GPU producer
    V-->>Q: Producer completed
    P->>V: Step 2 - create replacement render-finished semaphore
    V-->>P: Replacement semaphore
    Note over P: Old semaphore is retired after its producer completes
    P->>V: Step 3 - release acquired image
    V-->>P: Release result
    P->>P: Mark recreation pending
    P-->>A: FrameResult with submission and presentation error
```

## Notes

**Enqueued results.** Success, suboptimal, out-of-date and surface-lost results
are treated as enqueued. Their presentation record and present fence remain
tracked; this recovery applies only when no request was enqueued. Surface loss
still faults window presentation, and out-of-date or suboptimal outcomes request
recreation while preserving an accepted frame's completion point.

**Distinct semaphore paths.** Before submission, the cleanup submit consumes the
acquire semaphore; there is no render-finished signal to replace. After
submission, the GPU producer has signaled render-finished, but no present waited
on it, so cleanup replaces that semaphore after the producer completes.

**Retained recovery.** If the committed wait or replacement semaphore creation
fails after submission, drain can continue from the retained image and next
cleanup action. A failed release has an unconfirmed effect and is not repeated.
The shared drain behavior is described by
[UC Drain frame and presentation use](drain-presentation.md).

### Variants and errors

|                  | Point and condition | Response | Resulting state and next action |
|------------------|---------------------|----------|---------------------------------|
| **Variant&nbsp;1** | Before Step 1: present succeeds, is suboptimal or out-of-date | Keep the enqueued presentation record and its fence | Return `Presented` or `RecreatePending` with the `FrameSubmission`; do not run this recovery |
| **Error&nbsp;1** | Before Step 1: present reports surface lost | Keep the `FrameSubmission`, store the Vulkan error in `FrameResult::presentation`, and fault presentation | The request is treated as enqueued; no automatic surface recovery is promised |
| **Error&nbsp;2** | Before Step 1: present reports device lost | Keep the `FrameSubmission`, store the Vulkan error in `FrameResult::presentation`, and fault presentation | Do not retry present or cleanup work on the lost device |
| **Error&nbsp;3** | Step 1 or 2: producer wait or replacement semaphore creation fails | Keep the `FrameSubmission`, store the cleanup error in `FrameResult::presentation`, and retain pending recovery | Drain can resume the committed wait or replacement step |
| **Error&nbsp;4** | Step 3: image release fails | Keep the `FrameSubmission`, store the release error in `FrameResult::presentation`, and fault presentation | Release is unconfirmed; drain must not repeat it or claim the generation is safe |

## Related information

- [UC Render and present an application view](render-view.md) identifies both
  points where the normal frame path can enter cleanup.
- [UC Drain frame and presentation use](drain-presentation.md) explains
  completion and presentation waits during cleanup.
- [Resources and frames](../design/contracts/resources.md#frame-and-window-state)
  owns the retirement guarantees for slots, semaphores and swapchain images.
- The [swapchain image release specification](https://docs.vulkan.org/refpages/latest/refpages/source/VkReleaseSwapchainImagesInfoKHR.html)
  requires prior image use to have completed.
- The [presentation-fence specification](https://docs.vulkan.org/refpages/latest/refpages/source/VkSwapchainPresentFenceInfoKHR.html)
  defines when present-associated resources can be destroyed.
