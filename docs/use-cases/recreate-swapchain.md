# Suspend presentation and recreate the swapchain

## Goal and boundary

An application with a windowed `Engine` calls `RenderFrame::render(view)` as it
processes window changes. On each render call, **Panda** checks the window's
framebuffer extent and either suspends frame work or ensures a matching
swapchain generation exists. The flow ends with a suspended result, a usable
generation that continues into the [UC Render and present an application view](render-view.md),
or an error. The application owns event processing and decides when to call
again; `Engine` borrows the `WindowSurface` for its lifetime under the
[ownership contract](../design/contracts/resources.md#ownership).

`WindowSurface::getFramebufferExtent()` returns a `glm::uvec2` in framebuffer
pixels, not logical window-content units; x is width and y is height. Panda
samples it during the frame call rather than relying on a resize callback.
The application can also query `WindowRenderer::getSupportedPresentationModes()`
and call `setPresentationMode()`. A supported request is held until the next
nonzero frame call. Read `getEffectivePresentationMode()` to inspect the current
generation.

## Preconditions

1. **Live windowed Engine.** The `Engine` has a usable presentation service and
   calls are serialized on its execution thread. An Engine created while the
   framebuffer is zero-sized may not have a swapchain generation yet.

## Main flow

1. **Render the frame.** After `WindowRenderer::beginFrame()` returns a frame
   scope, the application calls `RenderFrame::render(view)`; `WindowPresentation`
   prepares the current window generation before acquiring an image.
2. **Read the framebuffer extent.** `WindowPresentation::prepareWindowFrame()` asks the
   borrowed `WindowSurface` for the current pixel extent.
3. **Check the generation.** For a nonzero extent,
   `WindowPresentation::ensureWindowGeneration()` reuses the current generation when
   its extent and presentation mode match the requests and recreation is not
   pending. Otherwise it starts a replacement.
4. **Drain prior presentation use.** `WindowPresentation::recreate()` calls `drain()` so
   submitted frame work, acquired-image recovery and pending presentation fences
   are settled before generation resources are released. See the
   [UC Drain frame and presentation use](drain-presentation.md).
5. **Build a replacement.** `createSwapchainGeneration()` queries current
   surface support, creates a swapchain using the old handle when one exists,
   then creates the per-image views and synchronization objects.
6. **Publish the complete generation.** Only after all generation resources are
   created does `WindowPresentation` replace its current owner and clear the pending
   flag.
7. **Continue the frame.** The same `RenderFrame::render(view)` call proceeds to the
   acquire, clear, submit and present sequence in
   [UC Render and present an application view](render-view.md).

```mermaid
sequenceDiagram
    participant A as Application
    participant C as Engine
    participant F as RenderFrame
    participant P as WindowPresentation
    participant S as WindowSurface
    participant V as Vulkan
    A->>C: Step 1 - beginFrame()
    C-->>A: RenderFrame
    A->>F: Step 1 - render(view)
    F->>P: Step 1 - prepare the window generation
    P->>S: Step 2 - getFramebufferExtent()
    S-->>P: Framebuffer pixel extent
    alt Zero width or height
        P-->>F: Step 2 - Suspended, no image acquired
        F-->>A: Step 2 - Suspended result
    else Nonzero extent
        P->>P: Step 3 - compare extent, requested mode and recreation state
        opt No generation, changed extent or mode, or recreation pending
            P->>P: Step 4 - drain prior frame and presentation use
            Note over P: Step 4 - UC Drain frame and presentation use
            P->>V: Step 5 - query surface support and create swapchain
            V-->>P: New swapchain
            P->>V: Step 5 - create image views and synchronization objects
            V-->>P: Complete generation
            P->>P: Step 6 - publish generation and clear pending flag
        end
        P->>F: Step 7 - continue normal frame work
        Note over P,C: Step 7 - UC Render and present an application view
        F-->>A: Step 7 - FrameResult or Error
    end
```

## Notes

**Suspension keeps the existing generation.** A zero framebuffer extent returns
`FrameResult::Status::Suspended` without acquiring an image or consuming a frame slot. If a
generation already exists, it remains owned while minimized. After restoration,
Panda recreates it if the extent or mode changed or recreation was already pending;
an Engine created at zero extent has no generation, so its first nonzero frame
call creates one.

**A frame can request recreation without a size change.** An out-of-date acquire,
or an out-of-date/suboptimal present, can return `RecreatePending`. The next
`RenderFrame::render(view)` retries generation preparation even if the sampled extent
matches; [UC Render and present an application view](render-view.md#variants-and-errors) explains
which outcomes already submitted GPU work.

**Publication follows complete preparation.** The current generation is replaced
only after the swapchain images and their views and synchronization objects are
ready. Draining first makes it safe to release old generation resources once a
replacement is published.

**The Vulkan creation call is the retirement boundary.** A failed surface check
leaves the current generation owned. If Vulkan was called with the old swapchain
handle, `WindowPresentation` releases the retired generation and retries without
it. Local RAII owners release any partially built replacement.

## Variants and errors

|                    | Point and condition                                                                     | Response                                                                          | Resulting state and next action                                                                                                                                    |
|--------------------|-----------------------------------------------------------------------------------------|-----------------------------------------------------------------------------------|--------------------------------------------------------------------------------------------------------------------------------------------------------------------|
| **Variant&nbsp;1** | Step 2: framebuffer width or height is zero                                             | Return `FrameResult::Status::Suspended` without acquire or frame submission       | Keep processing window events; after restoration, call again and recreate if needed                                                                                |
| **Variant&nbsp;2** | Step 3: the current generation matches and recreation is not pending                    | Reuse it and continue to the normal frame path                                    | No drain or replacement is needed                                                                                                                                  |
| **Variant&nbsp;3** | Step 3: no generation exists, the extent or mode changed, or a prior frame requested recreation | Drain and build a complete generation before acquiring an image                   | On success, the same call continues through the normal frame path                                                                                                  |
| **Error&nbsp;1**   | Step 2: framebuffer extent query fails                                                  | Return that error without replacing the generation                                | Resolve the window-surface failure before retrying                                                                                                                 |
| **Error&nbsp;2**   | Step 4: drain times out or cannot confirm acquired-image/presentation retirement        | Return the drain error and do not create a replacement                            | Any existing generation remains owned; a later call can retry if presentation remains usable. See the [UC Drain frame and presentation use](drain-presentation.md) |
| **Error&nbsp;3**   | Step 5: surface configuration or generation creation fails                              | Return the error and release the old generation if Vulkan retired it               | Retry with the old handle only if it remains live. If surface checks return `Unsupported`, restore the last effective mode request.                              |

### Error 3 - Failed generation replacement

Entry state: the previous generation has drained, but creating its replacement
returned an error.

```mermaid
sequenceDiagram
    participant P as WindowPresentation
    participant V as Vulkan
    participant A as Application
    alt Surface checks failed before swapchain creation
        P->>P: Keep the old generation
        P-->>A: Return the surface check error
    else Vulkan retired the old swapchain
        P->>P: Release partial replacement and old generation
        P-->>A: Return the creation error
        A->>P: Later nonzero frame render(view)
        P->>V: Retry generation creation without an old swapchain
        V-->>P: Complete generation
        P-->>A: Continue the normal frame path
    end
```

## Outcomes

**Suspended.** No image was acquired and no frame work was submitted. The
application continues processing events and calls again when it wants to resume.

**Ready.** A complete generation matches the current window state, and the call
continues into ordinary frame processing. The frame result and its completion
meaning are described by the [UC Render and present an application view](render-view.md).

**Error.** The returned error identifies the failed query, drain or generation
creation. The current generation is released after retirement. While recreation
is pending without a generation, `getEffectivePresentationMode()` returns no value.

## Related information

- [Resources and frames](../design/contracts/resources.md#frame-and-window-state)
  defines suspended state, safe recreation and the old-swapchain failure rule.
- [UC Render and present an application view](render-view.md) describes
  the frame path that resumes after generation preparation.
- [UC Drain frame and presentation use](drain-presentation.md) explains the queue
  completion, acquired-image recovery and present-fence boundaries.
- [Frame rendering and benchmark smoke test](../development/tasks/frame-rendering.md)
  records the implemented resize and frame-reuse scope.
