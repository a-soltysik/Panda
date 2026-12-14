# Render and present an application view

## Goal and boundary

An application supplies a `RenderView` to a frame from a window-enabled `Engine`.
Panda validates the view, records it to the acquired swapchain image, submits the
GPU work and requests presentation. The flow ends with a `FrameResult` or an
`Error`; completion of GPU work and display are separate events.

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
2. **Begin the frame.** Call `WindowRenderer::beginFrame()`. If ImGui is enabled,
   draw the UI and apply application edits through the returned frame.
3. **Render the view.** Call `RenderFrame::render(view)`. It finalizes pending UI
   draw data, validates the view and dispatches it to window presentation.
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
    A->>W: Step 2 - beginFrame()
    W-->>A: RenderFrame
    opt ImGui enabled
        A->>A: Draw UI and apply application edits
    end
    A->>F: Step 3 - render(view)
    F->>W: Dispatch the view
    W->>W: Validate view and resource ownership
    W->>U: Collect completed uploads and check required uploads
    U-->>W: Upload state
    W->>P: Step 4 - render validated view
    P->>V: Check framebuffer extent and swapchain generation
    opt View contains a skybox or draws
        P->>E: Prepare HDR attachments and output pipeline
    end
    P->>E: Step 5 - wait for slot and retain view resources
    P->>V: Step 5 - acquire image and wait for its present fence
    P->>E: Step 6 - record FrameOutput
    alt View has no skybox or draws
        E->>V: Clear output to transformed background color
    else View has renderable content
        Note over E,V: Step 6 - UC Render a view through the shared HDR path
    end
    P->>V: Transition output image to present layout
    P->>Q: Step 7 - submit, wait on acquire and signal render-finished plus timeline
    Q-->>P: Accepted completion value
    P->>E: Commit slot completion and frame state
    P->>V: Step 8 - queue presentation with the image present fence
    V-->>P: Present outcome
    P-->>W: FrameResult or Error
    W-->>F: Result<FrameResult>
    F-->>A: Result<FrameResult>
```

A successful `Rendered` result means submission succeeded and the presentation
request was accepted. Its `CompletionPoint` tracks submitted GPU work; it does
not mean that the GPU has completed the work or that the image reached the
display.

## Notes

**Capture.** `WindowRenderer::renderWithCapture(view, target)` writes the same
rendered scene to an SDR target and the acquired swapchain image, then follows
the window presentation outcome above. It renders the scene once. CPU pixels are
a separate `readPixels(target, completion)` operation described in
[UC Render a view to an image](render-offscreen-view.md).

**Shared rendering.** The HDR rendering, resolve and SDR output pass have one
owner in [UC Render a view through the shared HDR path](render-hdr-output.md).
Window presentation supplies its output and remains responsible for submitting
and presenting it.

## Variants and errors

|                  | Point and condition | Response | Resulting state and next action |
|------------------|---------------------|----------|---------------------------------|
| **Variant&nbsp;1** | Step 3: the caller uses `renderWithCapture()` | Record the same HDR scene to the window and capture target | The `FrameResult` describes window presentation; readback waits separately for the target's render |
| **Variant&nbsp;2** | Step 6: the view has no skybox or draws | Clear the SDR output directly | Submit and present the clear without creating HDR attachments |
| **Variant&nbsp;3** | Step 4: framebuffer extent is zero | Return `Suspended` without acquiring an image | Process window events and retry after the extent becomes nonzero |
| **Variant&nbsp;4** | Step 5: acquire returns timeout or not-ready | Return `Skipped` without a completion point | No image or frame submission was consumed |
| **Variant&nbsp;5** | Step 5: acquire is out-of-date or suboptimal; Step 8: present is suboptimal/out-of-date | Return `RecreatePending` | An out-of-date acquire has no completion point; an acquired suboptimal image or accepted present keeps its submitted completion point. Retry at the next safe frame boundary |
| **Error&nbsp;1** | Step 3: view validation fails | Return the validation error before acquisition | Correct the view or its resource ownership before retrying |
| **Error&nbsp;2** | Step 6 or 7: recording or submission fails after acquisition | Return the operation error after acquired-image cleanup where the device remains usable; see [UC Recover a window frame](recover-presentation.md#before-gpu-submission) | Failed work is not presented; failed cleanup faults presentation |
| **Error&nbsp;3** | Step 8: present fails without enqueuing a request | Recover the submitted producer and acquired image; see [UC Recover a window frame](recover-presentation.md#after-gpu-submission) | The submitted work is not rolled back; recreation is requested after cleanup |
| **Error&nbsp;4** | Step 7 or 8: device or surface is lost | Return the Vulkan error and fault window presentation | Automatic surface or device reconstruction is not promised |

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
