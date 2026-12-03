# Use the interactive model viewer

## Goal and boundary

An application opens a windowed scene viewer, imports models, edits scene objects,
adds lights and draws spatial debug markers. The flow starts after command-line
options are parsed and ends when the user closes the window or the application
reports an unrecoverable Engine error. **The application** owns its window, Engine,
Scene, editor state and frame loop. **Panda** provides rendering, scene validation,
model import and the small camera/debug utilities.

This is the runnable `examples/application` flow. Its UI is application code; it is
not a scene-editor framework supplied by Panda. Headless ImGui rendering is covered
by the [scene and tools contract](../design/contracts/scene.md#imgui-and-prototype-utilities).

## Preconditions

1. The application has a usable Vulkan device and can create its requested window.
2. The built-in scene assets and studio environment are available beneath the
   configured asset root. Runtime model imports use paths relative to the process
   working directory.

## Main flow

1. **Create the viewer.** `Application` creates a `Window`, creates an Engine with
   `EngineOptions::enableImGui`, then loads or builds the initial `Scene`. The Engine
   borrows the Window for its lifetime. The application loads its studio environment
   and initializes editor settings from the Scene.
2. **Begin a frame.** After processing window input and checking the framebuffer
   extent, the application calls `WindowRenderer::beginFrame()`. A nonzero extent
   produces a `RenderFrame` with the Engine-owned ImGui context. A zero extent waits
   for window input and skips drawing.
3. **Collect editor actions.** `drawApplicationEditor()` displays the scene
   hierarchy, inspector, camera controls, model import, light creation, debug
   markers, light/camera gizmo toggles and application settings. It returns an
   `EditorActions` value; panel drawing does not directly mutate `Scene`.
4. **Apply the update.** `applyEditorActions()` applies checked Scene edits and
   creates requested lights. A model request calls `Importer::loadModel()` and then
   `ImportedAsset::instantiate()`. Added debug markers remain in `EditorState`,
   outside the Scene. `updateEditorCamera()` asks the camera utility to apply current
   ImGui input to the active camera pose; the utility ignores input captured by UI.
5. **Prepare the render view.** The application creates a `RenderView` from the
   updated Scene, then `appendDebugVisuals()` adds enabled light/camera gizmos and
   user-created markers. Those draws use world-space coordinates and depth testing
   by default; with both gizmos disabled and no markers, the Scene render view is
   unchanged.
6. **Render and present.** The application calls `RenderFrame::render(view)`. The
   frame finalizes ImGui draw data before the Engine renders the Scene and debug
   draws, then presents the result. A suspended result waits for a window event
   before the next iteration.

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
    participant D as Debug draw
    U->>A: Start viewer with optional load/import path
    A->>W: Create window
    A->>E: Create Engine with ImGui enabled
    A->>S: Load or build initial scene
    loop Each active frame
        A->>W: Process input and query framebuffer extent
        alt Extent is zero
            A->>W: Wait for input
        else Extent is nonzero
            A->>E: Step 2 - beginFrame()
            E-->>A: RenderFrame and ImGui context
            A->>UI: Step 3 - draw panels from scene snapshot
            UI-->>A: EditorActions
            A->>S: Step 4 - apply checked scene edits and create lights
            opt User requested a model
                A->>I: loadModel(engine, working directory, path)
                I-->>A: ImportedAsset or Error
                A->>S: Instantiate imported asset
            end
            A->>S: Update active camera from captured input
            A->>S: Step 5 - createRenderView(aspect ratio)
            A->>D: Append enabled gizmos and user markers
            A->>F: Step 6 - render(view)
            F->>E: Finalize ImGui and render view
            E-->>F: FrameResult or Error
            F-->>A: FrameResult or Error
        end
    end
    U->>W: Request close
    A->>A: Release Scene, Engine and Window
```

## Notes

**Update boundary.** UI functions return values describing requested changes. The
application applies them after drawing and before camera navigation and render-view
creation. Scene setters validate each edit and return an error that the inspector
shows on the next frame.

**Transient debug data.** Enabled light/camera gizmos are regenerated from the Scene
each frame. User-created markers and the gizmo toggles are application state; they
are not Scene entities and `saveScene()` does not serialize them.

**Schematic light gizmos.** Point-light spheres and spot cones are scaled to one
quarter of the light's actual range to keep them near the directional-arrow size.
They indicate type and direction, not the exact attenuation boundary.

**Ownership.** The Engine borrows the Window and the Scene retains Engine-owned
resource handles. The application releases editor/Scene state before the Engine and
releases the Engine before its Window; see the [resource ownership contract](../design/contracts/resources.md#ownership).

## Variants and errors

|                    | Point and condition | Response | Resulting state and next action |
|--------------------|---------------------|----------|---------------------------------|
| **Variant&nbsp;1** | Step 2: the framebuffer extent is zero | Wait for input and skip UI, updates and rendering | Recheck the extent on the next loop iteration |
| **Variant&nbsp;2** | Step 4: a runtime model import is requested | Load the asset, then instantiate it in the Scene | On success, the new objects appear in the next snapshot; debug markers remain application-owned |
| **Error&nbsp;1** | Step 1: window, Engine, initial scene or environment creation fails | Propagate the creation error to the application entry point | The viewer loop does not start; already-created owners are released |
| **Error&nbsp;2** | Step 4: import or a Scene edit fails | Keep the prior Scene state for the failing operation and show the error | The application can continue editing after the user corrects the request |
| **Error&nbsp;3** | Step 6: frame creation or rendering fails | Propagate the error to the application entry point | Normal owner destruction releases the viewer's Scene, Engine and Window |

## Outcomes

**Success.** The viewer presents the current Scene with its lights and transient
debug visuals. Camera navigation and UI edits affect the next prepared render view.

**Failure.** An operation returns its error; the application stops only when the
frame loop treats the failure as unrecoverable. A failed runtime model import does
not instantiate a partial asset.

## Related information

- [Scene and tools contract](../design/contracts/scene.md#imgui-and-prototype-utilities)
  defines optional ImGui rendering, scene-independent utilities and edit ownership.
- [UC Render and present an application view](render-view.md) explains what the
  final frame call validates, submits and presents.
- [UC Save and load a scene document](save-load-scene-document.md) explains which
  Scene state is persisted and which application state must be rebuilt.
- [Panda example application](../../examples/application/README.md) documents its
  panels, camera bindings and command-line options.
