# Render and present an application view

## Goal and boundary

An application supplies a `RenderView` to a frame from a window-enabled `Engine`.
Panda validates the view, records it to the acquired swapchain image, submits the
GPU work and requests presentation. The flow returns a `FrameResult` or an outer
`Error`. The result separates the optional accepted `FrameSubmission` from the
`Result<PresentationStatus>`; a presentation error after submission keeps the
completion token available. GPU completion and display are separate events.

**The application** owns its scene data and Engine lifetime. **Panda** validates
the view, retains the GPU resources used by submitted work and manages the window
frame and swapchain image state. Core rendering does not require the optional
Scene library.

## Preconditions

1. A live Engine was created with a window surface, window rendering is enabled,
   and calls on it are serialized on its execution thread.

## Main flow

1. **Build the view.** Supply the camera, lights, optional skybox, mesh or
   procedural draws, and background color in `RenderView`. Resources must belong
   to this Engine and required uploads must have been submitted. The rendering
   contract defines supported inputs and validation.
2. **Begin the frame.** Call `WindowRenderer::beginFrame()`. It reserves the
   Engine's single open frame scope. Optionally pass a same-Engine
   `OffscreenTarget` to capture the tone-mapped scene before UI composition.
   If ImGui is enabled, draw the UI and apply application edits through the
   returned scope.
3. **Render the view.** Call `RenderFrame::render(view)` once. It finalizes UI
   draw data, validates the view and dispatches the frame. If capture was
   requested, the target receives the scene before UI while the window receives
   the UI overlay.
4. **Prepare the window output.** `WindowPresentation::prepareWindowFrame()`
   checks the framebuffer extent and swapchain generation. A zero extent
   suspends the frame before acquisition. For renderable content,
   `FrameExecution` prepares the shared HDR attachments and output pipeline;
   a clear-only view needs no HDR renderer.
5. **Acquire an image and retain inputs.** `FrameExecution::prepareSlot()` waits
   for the selected execution slot's prior GPU work and retains the view
   resources. `WindowPresentation` then acquires a swapchain image and waits for
   that image's pending presentation fence before reuse.
6. **Record the output.** `WindowPresentation` begins recording and supplies a
   borrowed `FrameOutput`. `FrameExecution` records either the transformed
   background clear or the shared HDR path. `WindowPresentation` owns the
   output-image layout transitions.
7. **Submit the frame.** `SubmissionQueue` waits on the acquire semaphore and
   submits the commands, signaling the per-image render-finished semaphore and
   Engine timeline. Only accepted submission commits the completion value and
   frame state.
8. **Present the image.** `WindowPresentation::presentFrame()` queues the image
   with its presentation fence and returns the frame outcome to the application.

```mermaid
sequenceDiagram
    participant A as Application
    participant W as WindowRenderer
    participant F as RenderFrame
    participant U as UploadManager
    participant P as WindowPresentation
    participant E as FrameExecution
    participant Q as SubmissionQueue
    participant V as Vulkan
    A->>A: Step 1 - build RenderView
    A->>W: Step 2 - beginFrame(optional capture target)
    W-->>A: Reserved RenderFrame
    opt ImGui enabled
        A->>A: Draw UI and apply application edits
    end
    A->>F: Step 3 - render(view)
    F->>W: Dispatch the view and optional capture
    W->>W: Validate view and target ownership
    W->>U: Collect completed uploads and check required uploads
    U-->>W: Upload state
    W->>P: Step 4 - render validated view
    P->>V: Check framebuffer extent and swapchain generation
    opt View contains a skybox or draws
        P->>E: Prepare HDR attachments and output pipeline
    end
    P->>E: Step 5 - wait for slot and retain view resources
    P->>V: Step 5 - acquire image and wait for its present fence
    P->>E: Step 6 - record the scene output
    opt Capture target supplied
        E->>V: Write tone-mapped scene pixels to capture target
    end
    opt ImGui enabled
        E->>V: Composite UI on the window output only
    end
    P->>V: Transition window output to present layout
    P->>Q: Step 7 - submit, wait on acquire and signal render-finished plus timeline
    Q-->>P: Accepted completion value
    P->>E: Commit slot completion and frame state
    P->>V: Step 8 - queue presentation with the image present fence
    V-->>P: Present outcome or error
    P-->>W: FrameResult with submission and presentation result
    W-->>F: Result<FrameResult>
    F-->>A: Result<FrameResult>
```

`FrameResult::submission` is present only after the GPU accepts the render.
Its `FrameSubmission::completion` tracks submitted work, not GPU completion.
`PresentationStatus::Presented` means the backend accepted the presentation
request, not that the image reached the display. If presentation fails after
submission, the outer result still contains the `FrameSubmission` and the error
is stored in `FrameResult::presentation`. Errors before submission are returned
by the outer result.

## Notes

**Capture.** Pass the target to `WindowRenderer::beginFrame(target)` and render
through the returned scope. Panda renders the scene once. The capture receives
tone-mapped SDR pixels before UI composition; the window still presents ImGui.
Request pixels separately with `OffscreenRenderer::beginReadback(target, completion)`,
observe the returned point through `SubmissionManager`, then receive them through
`ReadbackRequest::tryRead()`, as described in
[UC Render a view to an image](render-offscreen-view.md).

**Shared rendering.** The HDR rendering, resolve and SDR output pass have one
owner in [UC Render a view through the shared HDR path](render-hdr-output.md).
Window presentation supplies its output and remains responsible for submitting
and presenting it.

## Variants and errors

|                  | Point and condition | Response | Resulting state and next action |
|------------------|---------------------|----------|---------------------------------|
| **Variant&nbsp;1** | Step 2: the caller supplies a capture target | Record the scene once to the target and window; composite ImGui only on the window | The frame result describes window presentation; readback of the target is separate |
| **Variant&nbsp;2** | Step 6: the view has no skybox or draws | Clear the SDR output directly | Submit and present the clear without creating HDR attachments |
| **Variant&nbsp;3** | Step 4: framebuffer extent is zero | Return `PresentationStatus::Suspended` without a submission | Process window events and retry after the extent becomes nonzero |
| **Variant&nbsp;4** | Step 5: acquire returns timeout or not-ready | Return `PresentationStatus::Skipped` without a submission | No image or frame submission was consumed |
| **Variant&nbsp;5** | Step 5: acquire is out-of-date or suboptimal; Step 8: present is suboptimal/out-of-date | Return `PresentationStatus::RecreatePending` | An out-of-date acquire has no submission; an acquired suboptimal image or accepted present may carry its submission. Retry at the next safe frame boundary |
| **Error&nbsp;1** | Step 3: view validation fails | Return the validation error through the outer result before acquisition | Correct the view or its resource ownership before retrying |
| **Error&nbsp;2** | Step 6 or 7: recording or submission fails before acceptance | Return the operation error through the outer result after acquired-image cleanup where the device remains usable; see [UC Recover a window frame](recover-presentation.md#before-gpu-submission) | No frame submission is exposed; failed cleanup faults presentation |
| **Error&nbsp;3** | Step 8: presentation fails after GPU submission | Keep the accepted submission and place the error in `FrameResult::presentation`; see [UC Recover a window frame](recover-presentation.md#after-gpu-submission) | Submitted work is not rolled back; use the token to observe it, and follow the reported recovery state |
| **Error&nbsp;4** | Step 7 or 8: device or surface is lost | Return device loss before commit as an outer error; report a post-submit surface error in `FrameResult::presentation` | Presentation is faulted; automatic surface or device reconstruction is not promised |

## Related information

- [Rendering contract](../design/contracts/rendering.md) owns supported view
  inputs, rendering behavior and output formats.
- [UC Prepare a render view from scene objects](render-scene-transforms.md)
  describes one way the optional Scene library produces a view.
- [UC Render a view through the shared HDR path](render-hdr-output.md) explains
  the common scene-to-SDR output work.
- [UC Render a view to an image](render-offscreen-view.md) owns offscreen
  submission and readback, including the capture target.
- [UC Recover a window frame](recover-presentation.md) describes the two
  acquired-image cleanup paths.
- [UC Suspend presentation and recreate the swapchain](recreate-swapchain.md)
  explains resize, suspension and swapchain replacement.
- [Frame and window state](../design/contracts/resources.md#frame-and-window-state)
  defines completion, slot and presentation-fence lifetimes.
