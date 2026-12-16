# Run a window event loop

## Goal and boundary

An application keeps its native window responsive, skips work while its
framebuffer is unavailable, and exits after a close request. It can use
`Window::runLoop()` or own the loop with the same window operations.

`Window::runLoop()` handles close checks, framebuffer queries, event polling and
waiting. Its synchronous, non-stored callback receives `Window::FrameInfo` with
the framebuffer extent and active `deltaSeconds`, then returns
`Result<Window::LoopAction>`. It chooses `Continue` to poll events,
`WaitForEvents` to block, or `Stop` to exit successfully. The callback owns
application work and can begin and render a frame itself; Panda does not open a
frame before calling it. It cannot start a nested loop on the same GLFW session.

The helper waits before calling the callback whenever the framebuffer extent is
zero. `Window::isMinimized()` reports native iconification; rendering readiness
comes from `getFramebufferExtent()`. The first callback and the first callback
after either wait receive zero delta time. A custom loop remains useful when the
event order is part of the example, as in
[Scene hierarchy](../../examples/scene_hierarchy/README.md). `WindowSurface`
implementations that do not use Panda's GLFW `Window` own their event loop.
[UC Create an Engine](create-context.md) explains how a surface is borrowed by a
windowed Engine.

## Preconditions

1. Keep the `Window` alive while its loop runs. Destroy a windowed `Engine`
   before its borrowed `Window`.
2. Run the loop on the GLFW-owning thread, outside GLFW callbacks. Waiting
   requires at least one live Panda window and can block indefinitely.
3. Keep callback captures alive until `runLoop()` returns. The callback is
   synchronous, is not stored, and returns `Result<Window::LoopAction>`.

## Main flow

1. `runLoop()` reads the close request. A true flag exits successfully without
   destroying the window; a GLFW operation error is returned to the caller.
2. It reads the framebuffer extent. A zero width or height makes it wait for an
   event, reset its clock, and retry without calling the callback.
3. It calls the callback with `FrameInfo`. The callback updates application
   state and selects the next action.
4. `Continue` polls events, `WaitForEvents` waits and resets the clock, and
   `Stop` exits successfully without another iteration.
5. A callback error or exception ends the helper with that error; exceptions
   become `BackendFailure`. A nested loop on the same session returns
   `InvalidArgument`.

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
                W->>A: callback(FrameInfo)
                A->>A: Update application and optionally render
                alt Callback returns Continue
                    W->>G: Poll events
                else Callback returns WaitForEvents
                    W->>G: Wait for and process events
                    Note over W: Reset clock
                else Callback returns Stop
                    W-->>A: Return success
                else Callback errors or throws
                    W-->>A: Return error
                end
            end
        end
    end
```

## Manual loop

A custom loop checks the `Result<bool>` from `shouldClose()`, calls
`pollEvents()`, then queries `getFramebufferExtent()`. For a zero extent it calls
`waitForEvents()` and resets its clock; after an active frame it polls again.
The application handles the frame's `presentation` result, including
`Suspended`, and owns its clock. Keep this explicit version when teaching
event-loop control; otherwise, `Window::runLoop()` keeps window bookkeeping out
of a small rendering example.

## Variants and errors

| Condition | `Window::runLoop()` behavior | Result |
|---|---|---|
| Close requested | Stops before the next callback | Success; owners remain alive |
| Zero framebuffer extent | Waits, resets the clock and checks again | No callback for that iteration |
| Callback returns `WaitForEvents` | Waits and resets the clock | Next callback receives zero delta |
| Callback returns `Continue` | Polls events, then checks close state | Loop continues |
| Callback returns `Stop` | Stops immediately | Success |
| Callback returns an error or throws | Stops immediately | Returns the error; exceptions become `BackendFailure` |
| Extent query or event operation fails | Stops immediately | Returns the window error |
| Nested loop on the same GLFW session | Rejects before another iteration | `InvalidArgument` |
| A Result-returning window operation runs on the wrong thread | Stops immediately | Returns `InvalidArgument` before calling GLFW |
| Empty callback | Does not enter the loop | `InvalidArgument` |
| GLFW reports `GLFW_NOT_INITIALIZED` during a live session | Fails the session lifetime contract | Fatal programming error |

A resize can make image acquisition report `Suspended` after the callback
receives a nonzero extent. The application can return `WaitForEvents`; otherwise
the next iteration checks the new extent before another callback. See
[UC Suspend presentation and recreate the swapchain](recreate-swapchain.md).

## Related information

- [UC Create and release a native window](create-window.md) covers GLFW
  ownership and release order.
- [UC Render and present an application view](render-view.md) covers frame
  results and presentation.
- The [Scene hierarchy example](../../examples/scene_hierarchy/README.md) keeps
  a manual loop visible; the Simple scene, Compute, Custom shaders and Physics
  examples use `Window::runLoop()`.
