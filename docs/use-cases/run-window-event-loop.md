# Run a window event loop

## Goal and boundary

An application keeps its native window responsive, skips work while its
framebuffer is unavailable, and exits after a close request. It can use
`Window::runLoop()` or own the loop with the same window operations.

`Window::runLoop()` handles close checks, framebuffer queries, event polling and
waiting. Its callback receives `Window::FrameInfo`, with named
`framebufferExtent` pixels and `deltaSeconds` since its previous call. The
callback owns application work, such as updating a view, advancing compute or physics, and calling
`WindowRenderer::beginFrame()` and `RenderFrame::render(view)`. It returns the
frame result or an error. A `Suspended` result makes the helper wait for an event
before it tries again.

The first callback and the first callback after either suspension path receive a
zero time delta. A custom loop remains useful when the event order is part of the
example, as in [Scene hierarchy](../../examples/scene_hierarchy/README.md).
`WindowSurface` implementations that do not use Panda's GLFW `Window` own their
event loop. [UC Create an Engine](create-context.md) explains how a surface is
borrowed by a windowed Engine.

## Preconditions

1. Keep the `Window` alive while its loop runs. Destroy a windowed `Engine`
   before its borrowed `Window`.
2. Run the loop on the GLFW-owning thread, outside GLFW callbacks. Waiting
   requires at least one live Panda window and can block indefinitely.
3. Keep callback captures alive until `runLoop()` returns. The callback is
   synchronous and must return `Result<FrameResult>`.

## Main flow

1. `runLoop()` reads the close request. A true flag exits successfully without
   destroying the window; a GLFW operation error is returned to the caller.
2. It reads the framebuffer extent. A zero width or height makes it wait for an
   event, reset its clock, and retry without calling the callback.
3. It calls the callback with `FrameInfo` containing the current extent and
   elapsed active time. The callback decides the order of application updates
   and rendering.
4. If the callback returns `FrameResult::Status::Suspended`, the helper waits
   for an event and resets the clock. Otherwise, it polls GLFW events before
   checking the close request again.
5. A window or callback error ends the helper and is returned to the caller.

```mermaid
sequenceDiagram
    participant A as Application
    participant W as Window
    participant G as GLFW
    loop Window::runLoop
        W->>G: Check close request
        alt Close requested
            W-->>A: Return success
        else Continue
            W->>G: Read framebuffer extent
            alt Extent is zero
                W->>G: Wait for and process events
                Note over W: Reset clock and skip the callback
            else Extent is available
                W->>A: callback(extent, deltaSeconds)
                A->>A: Update application state
                A->>A: Begin frame and render view
                alt Callback returns an error
                    W-->>A: Return callback error
                else Frame is suspended
                    W->>G: Wait for and process events
                    Note over W: Reset clock so the next callback gets zero delta
                else Frame is active
                    W->>G: Poll and process events
                end
            end
        end
    end
```

## Manual loop

A custom loop follows the same order: check the `Result<bool>` from
`shouldClose()`, query `getFramebufferExtent()`, skip frame work and call
`waitForInput()` for a zero extent, then poll with `processInput()` after an
active frame. If rendering returns `Suspended`, wait instead of polling. The
application owns the clock and must restart it after either wait so the next
update does not include paused time. Keep this explicit version when teaching
event-loop control; otherwise, `Window::runLoop()` keeps window bookkeeping out
of a small rendering example.

## Variants and errors

| Condition | `Window::runLoop()` behavior | Result |
|---|---|---|
| Close requested | Stops before the next callback | Success; owners remain alive |
| Zero framebuffer extent | Waits, resets the clock and checks again | No callback for that iteration |
| Callback returns `Suspended` | Waits, resets the clock and checks again | Next callback receives zero delta |
| Callback returns another frame status | Polls events, then checks close state | Loop continues |
| Callback returns an error | Stops immediately | Returns that error |
| Extent query or event operation fails | Stops immediately | Returns the window error |
| A Result-returning window operation runs on the wrong thread | Stops immediately | Returns `InvalidArgument` before calling GLFW |
| Empty callback | Does not enter the loop | `InvalidArgument` |
| GLFW reports `GLFW_NOT_INITIALIZED` during a live session | Fails the session lifetime contract | Fatal programming error |

`FrameResult::Status::Suspended` can occur when the framebuffer changes after
the extent query but before image acquisition. The next callback reads the new
extent, allowing the renderer to recreate its swapchain as needed. See [UC
Suspend presentation and recreate the swapchain](recreate-swapchain.md).

## Related information

- [UC Create and release a native window](create-window.md) covers GLFW
  ownership and release order.
- [UC Render and present an application view](render-view.md) covers frame
  results and presentation.
- The [Scene hierarchy example](../../examples/scene_hierarchy/README.md) keeps
  a manual loop visible; the Simple scene, Compute, Custom shaders and Physics
  examples use `Window::runLoop()`.
