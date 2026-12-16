# Render a view to an image

## Goal and boundary

An application renders a `RenderView` into an Engine-owned `OffscreenTarget` by
calling `OffscreenRenderer::beginFrame(target)` and then
`RenderFrame::render(view)`. When CPU pixels are needed, it requests an asynchronous
copy and later receives RGBA bytes from a `ReadbackRequest`. Rendering submits GPU
work without presenting a window frame.

**The application** supplies the view, chooses a target per render, and keeps the
owning `Engine` alive. **Panda** validates ownership and view resources, retains
them through GPU completion, and defines the readback layout. A target belongs to
the Engine that created it.

## Main flow

1. **Create the target.** The application calls
   `Engine::getResourceManager().createOffscreenTarget()` with a nonzero
   `glm::uvec2` extent in pixels (x is width, y is height). The current target
   format is RGBA8 sRGB.
2. **Build and upload the view.** The application supplies camera, lights, an
   optional skybox, mesh draws and procedural draws. A procedural draw uses a
   same-Engine camera program with procedural vertex input; it supplies explicit
   vertex and instance counts and named shader resources.
   Those resources may include read-only storage-buffer slices indexed by the
   shader. When a light casts shadows, the program supplies explicit shadow
   stages. A zero count skips that draw. A skybox is an uploaded, sampled square linear
   `Rgba16Float` cubemap from the same Engine. Required mesh and texture data must be uploaded; see
   [UC Upload a complete mesh payload into a batch](upload-mesh-payload.md) and
   [UC Upload texture contents or regions](upload-texture.md).
3. **Submit the render.** The application calls
   `Engine::getOffscreenRenderer().beginFrame(target)`, draws optional ImGui UI
   through the returned frame, then calls `RenderFrame::render(view)`.
   `OffscreenRenderer` validates the view and target, collects completed uploads,
   then lazily initializes `OffscreenRenderBackend` before recording the built-in rendering path. It
   prepares the shared HDR renderer and SDR output pipeline for mesh or procedural draws or a skybox,
   retains the target and view resources,
   then submits the command buffer on the Engine queue. Success returns a
   `FrameResult` with a `FrameSubmission` and
   `PresentationStatus::NotApplicable`. The submission carries its
   `CompletionPoint` and effective sample count. A skybox-only view uses one
   sample; mesh draws follow `RenderView::requestedSampleCount`.
4. **Submit a readback.** When CPU pixels are needed, the application calls
   `OffscreenRenderer::beginReadback(target, completion)` with a point covering
   that target's latest render. Panda validates the target and point, submits an
   image-to-buffer copy and returns a move-only `ReadbackRequest` with the copy's
   completion point. The Engine allows one active or unfinished readback at a time.
5. **Observe and receive.** The application passes the request's completion point
   to `SubmissionManager::pollCompletion()` or `waitCompletion()`, then calls
   `ReadbackRequest::tryRead()`. It returns tightly packed pixels when the copy is
   complete or an empty optional while the copy is still pending.

```mermaid
sequenceDiagram
    participant A as Application
    participant M as ResourceManager
    participant R as OffscreenRenderer
    participant F as RenderFrame
    participant U as UploadManager
    participant O as OffscreenRenderBackend
    participant D as ReadbackRequest
    participant S as SubmissionManager
    participant E as FrameExecution
    participant Q as SubmissionQueue
    participant V as Vulkan
    A ->> M: Step 1 - createOffscreenTarget(extent)
    M -->> A: OffscreenTarget
    A ->> A: Step 2 - build and upload view
    A ->> R: Step 3 - beginFrame(target)
    R -->> A: RenderFrame
    opt ImGui enabled
        A ->> A: Draw UI and apply application edits
    end
    A ->> F: Step 3 - render(view)
    F ->> R: Dispatch view and target
    R ->> R: Validate view and target
    R ->> U: Collect completed upload packets
    U -->> R: Collection result
    R ->> R: Reject material maps or skybox without a submitted upload
    R ->> O: Initialize lazily and submit offscreen frame
    O ->> E: Prepare HDR attachments and target-format output pipeline when needed
    O ->> E: Retain target and view resources and record content
    alt No mesh draws, procedural draws and no skybox
        E ->> V: Transition target and clear to the transformed solid background
    else Skybox, mesh or procedural draws
        Note over E, V: UC Render a view through the shared HDR path writes SDR pixels to the target
    end
    O ->> Q: Submit command buffer
    Q -->> O: CompletionPoint
    O -->> R: FrameResult with submission and NotApplicable presentation
    R -->> F: FrameResult
    F -->> A: FrameResult
    A ->> R: Step 4 - beginReadback(target, completion)
    R ->> R: Validate target, point and readback availability
    R ->> O: Submit target copy
    O ->> Q: Submit image-to-buffer copy
    Q -->> O: Copy CompletionPoint
    O -->> R: Readback ticket
    R -->> A: ReadbackRequest
    A ->> S: Step 5 - waitCompletion(request.getCompletionPoint(), timeout)
    S ->> Q: Wait for copy completion
    Q -->> S: Completed
    S -->> A: WaitStatus::Completed
    A ->> D: Step 5 - tryRead()
    D ->> O: Receive completed pixels
    O -->> D: ImageReadback
    D -->> A: ImageReadback
```

## Notes

**Output contract.** Pixels are top-to-bottom rows in RGBA order. RGB channels are
sRGB encoded, alpha is linear UNORM, and rows have no extra padding.
`ImageReadback::extent` uses the same x-width/y-height pixel order. Image-file
encoding is a separate `Panda::Tools` operation; see
[UC Write an image file](write-image-file.md).

**GPU work and readback.** Rendering writes a GPU image and does not copy it to host
memory. `beginReadback()` submits a copy without waiting on the CPU. The request's
completion point uses the Engine queue timeline, so the usual completion query and
wait operations apply. `tryRead()` never waits: it returns an empty optional until
the copy completes. Destroying an unread request does not wait; Engine retains the
copy resources until the GPU completes. A later request returns `ResourcesInUse`
while an earlier request is active or its abandoned copy is unfinished.

**Target reuse.** Each render names its target, so one renderer can target different
images across calls. The supplied completion must cover the latest render of the
chosen target; submitted work retains the target until it is safe to release. See
the [resource lifetime contract](../design/contracts/resources.md#frame-and-window-state).

**Sample count.** Request a count through `RenderView` and query supported choices
with `Engine::getSupportedSampleCounts()`. The query is available before a
window swapchain exists and applies to offscreen rendering. Multisampled mesh color is
resolved into a single-sample HDR image before tone mapping writes the SDR target
for readback or window capture. See
[UC Render a view through the shared HDR path](render-hdr-output.md).

**Window capture.** A windowed Engine can pass the target to
`WindowRenderer::beginFrame(target)` and render through that scope. Panda
renders once and captures the tone-mapped scene before composing ImGui on the
window. See [UC Render and present an application view](render-view.md).

## Variants and errors

| Condition                                                    | Result and next action                                                                                          |
|--------------------------------------------------------------|-----------------------------------------------------------------------------------------------------------------|
| Target extent is zero                                        | Return `InvalidArgument`; create a nonzero target.                                                              |
| Device does not support the fixed RGBA8 sRGB target usage    | Return `Unsupported`; use a compatible device.                                                                  |
| Target or view resource belongs to another Engine            | Return `InvalidArgument` before submission; create or upload it on the owning Engine.                           |
| Target has not been rendered, or completion is stale/foreign | `beginReadback()` returns `InvalidArgument`; render to this target and pass a point that covers its latest render. |
| Another readback request is active or its abandoned copy is unfinished | Return `ResourcesInUse`; receive the request or wait for the copy to complete before retrying. |
| `SubmissionManager::waitCompletion()` reaches its deadline | Return `WaitStatus::Timeout`; the request remains available. Poll or wait again before calling `tryRead()`. |
| `tryRead()` runs while the copy is pending | Return an empty optional; wait or poll for the request's completion point, then retry. |
| GPU submission, allocation or readback fails | Return the backend error; no pixels are returned. |

## Related information

- [Rendering contract](../design/contracts/rendering.md#offscreen-output) defines
  the shared rendering and image boundary.
- [UC Render a view through the shared HDR path](render-hdr-output.md) explains
  how the target receives tone-mapped SDR pixels.
- [UC Observe or wait for submitted GPU work](observe-completion.md) explains
  the copy completion point exposed by the readback request.
- [Frame and window state](../design/contracts/resources.md#frame-and-window-state)
  defines Engine-scoped completion and resource retention.
- [UC Observe or wait for submitted GPU work](observe-completion.md) explains the
  completion point returned by rendering.
