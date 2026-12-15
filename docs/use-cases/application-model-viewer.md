# Use the Panda Scene Studio

## Goal and boundary

`panda_example_app` opens the interactive scene editor displayed as **Panda - Scene Studio**. It loads or builds a Scene, applies editor actions, prepares a render view and presents frames until the user closes the window or the application reports an unrecoverable Engine error. The application owns the window, Engine, Scene, editor state and frame loop. Panda supplies rendering, Scene validation, import and optional camera/debug utilities.

This is the high-level flow for the Panda Scene Studio example. Its editor UI is application code, not a scene-editor framework supplied by Panda. Exact controls, asset paths and command-line options belong in the [example README](../../examples/application/README.md). Headless ImGui rendering is covered by the [scene and tools contract](../design/contracts/scene.md#imgui-and-prototype-utilities).

## Preconditions

1. The application can create its requested window and Engine.
2. The example's built-in models and studio environment are available in its configured asset root.

## Main flow

1. **Create the studio.** `Application` creates a `Window` and an Engine with `EngineOptions::enableImGui`, then loads or builds the initial Scene and applies the example's studio environment.
2. **Begin an active frame.** The application processes window input and checks the framebuffer. A zero extent waits for input and skips drawing; otherwise `WindowRenderer::beginFrame()` returns a `RenderFrame` with the Engine-owned ImGui context.
3. **Collect editor actions.** The editor reads a Scene snapshot and returns an `EditorActions` value describing requested edits, imports, lights and application settings. Drawing the panels does not mutate the Scene.
4. **Apply the update.** The application applies checked Scene edits and requested lights, imports a model through [UC Import and instantiate a static model](import-static-model.md), and updates camera navigation from input not captured by the UI. Debug markers and editor controls remain application-owned state.
5. **Prepare the render view.** The application creates a render snapshot from the updated Scene and appends the enabled light/camera gizmos and user-created debug markers.
6. **Render and present.** The application calls `RenderFrame::render(view)`. A suspended result waits for window input before the next iteration.

```mermaid
sequenceDiagram
    participant U as User
    participant A as Application
    participant W as Window
    participant E as Engine
    participant F as RenderFrame
    participant UI as Application editor
    participant S as Scene
    participant I as Importer
    U->>A: Start Scene Studio with optional scene document
    A->>W: Step 1 - Create window
    A->>E: Step 1 - Create Engine with ImGui enabled
    A->>S: Step 1 - Load or build initial Scene and apply studio environment
    loop Each active frame
        A->>W: Process input and query framebuffer extent
        alt Extent is zero
            A->>W: Wait for input
        else Extent is nonzero
            A->>E: Step 2 - beginFrame()
            E-->>A: RenderFrame and ImGui context
            A->>UI: Step 3 - Draw panels from a Scene snapshot
            UI-->>A: EditorActions
            A->>S: Step 4 - Apply checked edits and create requested lights
            opt User requested a model
                A->>I: Step 4 - loadModel(engine, working directory, path)
                I-->>A: ImportedAsset or Error
                A->>S: Step 4 - Instantiate complete imported hierarchy
            end
            A->>S: Step 4 - Update active camera from input not captured by UI
            A->>S: Step 5 - createRenderView(aspect ratio)
            A->>S: Step 5 - Append enabled gizmos and user markers
            A->>F: Step 6 - render(view)
            F->>E: Finalize ImGui and render the view
            E-->>F: FrameResult or Error
            F-->>A: FrameResult or Error
        end
    end
    U->>W: Request close
    A->>A: Release editor state and Scene before Engine and Window
```

## Notes

**Update boundary.** Editor functions return requested changes. The application applies them after panel drawing and before camera navigation and render-view creation. Scene setters validate each edit and the editor displays returned errors.

**Transient state.** User-created debug markers, camera bindings and gizmo toggles are not Scene entities and are not serialized by `saveScene()`. The example README explains which initial Scene state its `--save` option captures.

**Ownership.** The Engine borrows the Window. The Scene retains Engine-owned resource handles, so the application releases Scene and editor state before the Engine and the Engine before its Window; see the [resource ownership contract](../design/contracts/resources.md#ownership).

## Variants and errors

|                    | Point and condition | Response | Resulting state and next action |
|--------------------|---------------------|----------|---------------------------------|
| **Variant&nbsp;1** | Step 2: the framebuffer extent is zero | Wait for input and skip UI, updates and rendering | Recheck the extent on the next loop iteration |
| **Error&nbsp;1** | Step 1: loading the initial Scene or document returns an error | Print the error and exit before the studio loop | The application has not adopted a partial Scene; local owners are released normally |
| **Error&nbsp;2** | Step 1: window, Engine or studio environment creation fails inside `panda::expect` | Treat the failed expectation as fatal | The process aborts without stack unwinding |
| **Error&nbsp;3** | Step 4: a runtime model import or Scene edit returns an error | Display the error; a failed model instance publishes no partial hierarchy | Keep editing after correcting the request; other completed actions remain applied |
| **Error&nbsp;4** | Step 6: frame creation or rendering fails inside `panda::expect` | Treat the failed expectation as fatal | The process aborts without stack unwinding |

## Outcomes

**Success.** Scene Studio presents the current Scene with enabled gizmos and transient debug visuals. UI and camera updates affect the next prepared render view.

**Failure.** Returned editor and import errors are displayed while the application continues. Initialization errors end the application before the loop; fatal `panda::expect` failures abort without stack unwinding. Failed model instantiation leaves no partial imported hierarchy.

## Related information

- [UC Import and instantiate a static model](import-static-model.md) explains the imported asset, warning and publication boundaries.
- [UC Prepare a render view from scene objects](render-scene-transforms.md) explains how the Scene snapshot is built.
- [UC Save and load a scene document](save-load-scene-document.md) defines persisted Scene state and the new-Scene adoption boundary.
- [UC Render and present an application view](render-view.md) explains frame validation, submission and presentation.
- [Panda Scene Studio example](../../examples/application/README.md) documents its UI, controls, assets and CLI.
