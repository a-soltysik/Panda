# Create or reload a graphics shader program

## Goal and boundary

An application creates a context-bound `GraphicsProgram` from compiled SPIR-V and
may later replace its shared revision. Creation publishes a new program identity;
reload publishes a compatible revision of an existing identity. The rendering
contract owns the reflected interface and ABI rules. Renderer-specific pipelines
are prepared later, before recording a frame.

## Preconditions

1. The application uses a live `Engine` and serializes operations on it.
2. SPIR-V storage remains valid through the call and comes from shader output
   validated for the Vulkan target environment.

## Create the initial program

1. **Describe the program.** Pass camera stages, vertex input contract and
   shadow selection through `GraphicsProgramDesc`.
2. **Build and validate a private program.** `ResourceManager` delegates to
   `GraphicsProgram` to copy the code, reflect the variants and validate them
   against Panda's renderer interface. The
   [shader integration contract](../design/contracts/rendering.md#shader-integration)
   owns the shared layout rules.
3. **Publish the owner.** Return the fully validated `GraphicsProgram`. Copies
   share its Engine-bound program identity; the application may release its
   input storage.

```mermaid
sequenceDiagram
    participant A as Application
    participant M as ResourceManager
    participant P as GraphicsProgram
    participant R as Shader reflection
    A->>M: Step 1 - createGraphicsProgram(description)
    M->>P: Step 2 - create candidate program
    P->>R: Step 2 - Reflect camera and shadow variants
    R-->>P: Reflected layouts
    P-->>M: Validated program state
    M-->>A: Step 3 - Publish GraphicsProgram
```

### Creation variants and errors

|                  | Point and condition | Response | Resulting state and next action |
|------------------|---------------------|----------|---------------------------------|
| **Error&nbsp;1** | Step 2: reflection or renderer-interface validation fails | Return the error | No partially validated program is published |
| **Variant&nbsp;1** | Step 1: explicit shadow fragment is absent | Validate the explicit shadow vertex stage alone | The program records the supplied shadow selection |
| **Error&nbsp;2** | Step 1: StandardMesh shadow selection is used with a procedural vertex contract | Return the validation error | No program is published |

## Reload the shared revision

1. **Describe the candidate.** Supply the new camera and shadow stages and
   vertex input contract to `ResourceManager::reloadGraphicsProgram()`.
2. **Build a private candidate.** `GraphicsProgram` performs the same reflection
   and renderer-interface validation as initial creation. The current revision
   remains published while the candidate is prepared.
3. **Check compatibility.** `ResourceManager` compares the candidate's vertex
   contract and reflected interfaces with the current revision. The rendering
   contract defines which changes require a new program identity.
4. **Publish atomically.** On a match, `ResourceManager` replaces the shared
   identity's immutable current revision. Existing handle copies observe it.
5. **Prepare pipelines on use.** The renderer prepares required pipelines before
   recording the next frame that uses the revision. An error here is returned
   from rendering after the revision was published.

```mermaid
sequenceDiagram
    participant A as Application
    participant M as ResourceManager
    participant P as GraphicsProgram
    participant R as Shader reflection
    participant C as Pipeline cache
    A->>M: Step 1 - reloadGraphicsProgram(program, description)
    M->>P: Step 2 - Build private candidate
    P->>R: Step 2 - Reflect and validate candidate
    R-->>P: Candidate layouts
    P-->>M: Validated candidate
    M->>M: Step 3 - Compare current and candidate interfaces
    M->>M: Step 4 - Atomically publish matching revision
    M-->>A: Step 4 - Success
    A->>C: Step 5 - Render next frame
    C->>C: Step 5 - Prepare required pipelines before recording
```

### Reload variants and errors

|                  | Point and condition | Response | Resulting state and next action |
|------------------|---------------------|----------|---------------------------------|
| **Error&nbsp;1** | Step 2: reflection or renderer-interface validation fails | Return the error | The previous revision remains published |
| **Error&nbsp;2** | Step 3: candidate changes the live interface | Return `InvalidArgument` | The previous revision remains published |
| **Error&nbsp;3** | Step 5: pipeline creation fails | Return the render error | The new revision remains published; submitted work retains its old pipelines |
| **Variant&nbsp;1** | Step 3: candidate is compatible | Publish it to the shared identity | Copies of the handle observe the new revision |

## Related information

- [Shader integration](../design/contracts/rendering.md#shader-integration) owns
  binding, reflection, ABI and reload compatibility rules.
- [UC Render and present an application view](render-view.md) shows how a
  renderer uses a program revision.
- [UC Render a view to an image](render-offscreen-view.md) describes offscreen
  use of the same renderer.
