# Change runtime graphics settings

## Goal and boundary

An application chooses an MSAA request for each `RenderView` and may change the
presentation mode of a windowed `Engine`. `Engine::getSupportedSampleCounts()`
reports the internal HDR/depth attachment support from Engine creation, without
waiting for a window swapchain. Panda reports the effective sample count in the
submitted `FrameResult` and the effective mode from the current swapchain
generation. Offscreen rendering accepts the same per-view sample request but has
no presentation mode.

The application owns menus and saved preferences. Panda owns support checks,
frame-boundary application and replacement GPU resources.

## Main flow

1. **Query supported choices.** Ask `Engine::getSupportedSampleCounts()` for
   sample counts; the result applies to window, offscreen and capture rendering.
   For a window, query `WindowRenderer::getSupportedPresentationModes()` as well.
2. **Set requests.** Set `RenderView::requestedSampleCount` for the frame. For a
   window, `WindowRenderer::requestPresentationMode(mode)` validates and stores
   the requested mode.
3. **Apply at a frame boundary.** On the next nonzero window frame,
   `WindowPresentation` drains use of the current generation before creating and
   publishing a replacement for a changed presentation mode. If the view's
   sample request changes, `FrameExecution` waits for its execution slots before
   preparing replacement attachments. Offscreen rendering follows the sample
   request without acquiring or presenting a window image.
4. **Observe effective settings.** Read `FrameResult::submission->effectiveSampleCount`
   for the submitted view, `FrameSubmission::effectiveAnisotropyLimit` for the
   device-capped material filtering preset, and
   `WindowRenderer::getEffectivePresentationMode()` for the active window generation.

```mermaid
sequenceDiagram
    participant A as Application
    participant Eng as Engine
    participant W as WindowRenderer
    participant F as RenderFrame
    participant P as WindowPresentation
    participant E as FrameExecution
    participant Q as SubmissionQueue
    A->>Eng: Step 1 - query supported sample counts
    A->>W: Step 1 - query supported presentation modes
    A->>A: Step 2 - set requested sample count
    A->>W: Step 2 - requestPresentationMode(mode)
    A->>W: Step 3 - beginFrame()
    W-->>A: RenderFrame
    A->>F: Step 3 - render(view)
    F->>W: Dispatch the view
    W->>P: Step 3 - apply requested window mode at nonzero frame boundary
    P->>Q: Drain current GPU and presentation use
    Q-->>P: Prior generation is safe to replace
    P->>P: Create and publish replacement swapchain generation
    W->>E: Apply requested sample count
    E->>Q: Wait for frame-slot submissions before replacing attachments
    Q-->>E: Frame slots are complete
    E-->>W: Prepared output and effective sample count
    W-->>A: Step 4 - FrameResult and effective presentation mode
```

## Notes

**Sample count selection.** Panda chooses the highest supported count at or
below the request from 1x, 2x and 4x. The submitted `FrameResult::submission` reports the
effective count. Clear-only and skybox-only views use 1x.

**Resource safety.** Frame-slot completion protects attachments from in-flight
GPU use. Replacement attachments are prepared before publication; an allocation
failure keeps the previous configuration available for a later compatible
frame. The [frame and window state contract](../design/contracts/resources.md#frame-and-window-state)
owns this guarantee.

## Variants and errors

|                  | Point and condition | Response | Resulting state and next action |
|------------------|---------------------|----------|---------------------------------|
| **Variant&nbsp;1** | Step 2: the requested sample count exceeds device support | Select the highest supported count at or below the request | The returned frame result reports the effective count |
| **Variant&nbsp;2** | Step 2: the framebuffer extent is zero when a mode change is pending | Return `PresentationStatus::Suspended` without a submission or applying the mode | The request is applied at the next nonzero frame boundary |
| **Variant&nbsp;3** | Step 3: the caller renders offscreen | Apply the per-view sample request and return a `FrameSubmission` with its completion point and `NotApplicable` presentation | There is no presentation mode or window image; see [UC Render a view to an image](render-offscreen-view.md) |
| **Error&nbsp;1** | Step 2: the window does not support the requested presentation mode | Return `Unsupported` and keep requested/effective modes unchanged | Choose a supported mode |
| **Error&nbsp;2** | Step 3: replacement attachment allocation fails | Return the allocation error before submission | Existing attachments remain published; a later frame can retry |
| **Error&nbsp;3** | Step 3: swapchain replacement fails | Return the recreation error | Follow [UC Suspend presentation and recreate the swapchain](recreate-swapchain.md); the prior generation may already have been retired |

## Related information

- [Anti-aliasing and sampling](../design/contracts/rendering.md#anti-aliasing-and-sampling)
  defines sample selection and its limits.
- [Frame and window state](../design/contracts/resources.md#frame-and-window-state)
  defines safe replacement, request application and effective presentation mode.
- [UC Render and present an application view](render-view.md) shows the
  rendered frame and its presentation result.
- [UC Render a view to an image](render-offscreen-view.md) describes offscreen
  sample requests and capture readback.
