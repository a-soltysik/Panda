# Save and load a scene document

## Goal and boundary

An application saves editable Scene state and portable references to imported resources, or loads a document into a new Scene. The file refers to source assets; it does not embed those files. Loading starts with a live Engine and a regular scene document and ends with a fully reconstructed Scene or an error. The application adopts the returned Scene only after loading succeeds.

The document stores Scene data such as object IDs, hierarchy, transforms, visibility, cameras, lights, Scene settings, materials, environment and skybox references. It does not store editor controls, application configuration, transient debug markers or a checkpoint of simulation buffers.

## Save flow

1. **Export the Scene.** The application calls `saveScene(scene, path)`. Panda snapshots document data and identifies retained resources by their source origins.
2. **Encode portable references.** Panda writes paths relative to the destination document directory. Resources with the same normalized source file and selector share one asset entry and one canonical document ID. A resource without a portable source prevents serialization.
3. **Publish the document.** Panda serializes the complete JSON, writes it in a temporary directory beside the destination, then renames it into place.

```mermaid
sequenceDiagram
    participant A as Application
    participant IO as SceneFileIO
    participant S as Scene
    participant F as Filesystem
    A->>IO: Step 1 - saveScene(scene, path)
    IO->>S: Export document values and retained resource origins
    S-->>IO: SceneExport or Error
    IO->>IO: Step 2 - Deduplicate source file/selector pairs and remap asset IDs
    IO->>F: Step 3 - Write temporary JSON and rename to destination
    F-->>IO: Published file or Error
    IO-->>A: Success or Error
```

## Load flow

1. **Read and validate the document.** The application calls `loadScene(engine, path)`. Panda reads a regular file, parses the supported scene schema versions and validates document values and IDs before resolving resources.
2. **Resolve asset references.** Panda resolves each relative model path beneath the document directory, imports each canonical model file once, and selects the referenced mesh or texture by selector. Sidecars must remain beneath that directory. This step resolves resources; it does not instantiate the imported model hierarchy.
3. **Reconstruct a new Scene.** `SceneDocumentAdapter::fromDocument()` registers materials, creates document objects and their components, restores parent links and the active camera, and attaches the resolved resources.
4. **Return and adopt.** `loadScene()` returns the complete new Scene. The application replaces its active Scene only after that result succeeds.

```mermaid
sequenceDiagram
    participant A as Application
    participant IO as SceneFileIO
    participant F as Filesystem
    participant I as Importer
    participant S as Scene
    A->>IO: Step 1 - loadScene(engine, path)
    IO->>F: Read scene document
    F-->>IO: JSON text or Error
    IO->>IO: Step 1 - Parse schema and validate document
    loop Each referenced resource
        IO->>F: Step 2 - Resolve model path and sidecars beneath document directory
        F-->>IO: Canonical model file or Error
        opt Model file has not been imported yet
            IO->>I: Step 2 - loadModel(engine, document directory, relative file)
            I-->>IO: ImportedAsset or Error
        end
        IO->>I: Step 2 - Select referenced mesh or texture
        I-->>IO: Resource handle or Error
    end
    IO->>S: Step 3 - Reconstruct document objects and material assignments
    S-->>IO: Complete new Scene or Error
    IO-->>A: Step 4 - New Scene or Error
    A->>A: Adopt only after success
```

## Notes

**Scene reconstruction.** Scene documents restore their saved objects, not the source model tree. A saved object keeps its own ID, hierarchy and transform; model files supply the mesh and texture resources selected by the document. The [static model import use case](import-static-model.md) covers instantiating the source hierarchy for a newly imported model.

**Failure atomicity.** Serialization completes before the destination is replaced. A serialization, temporary write or rename error returns failure and leaves the previous document in place. Loading builds a new Scene value and returns no partial Scene; the application can keep its current Scene when loading fails.

**Portability.** Keep every referenced model and sidecar beneath the document directory when moving a scene. An existing reference outside that directory, a missing resource or an unportable resource prevents successful save/load. Reacquire restored objects by their saved `ObjectId`.

## Variants and errors

|                    | Point and condition | Response | Resulting state and next action |
|--------------------|---------------------|----------|---------------------------------|
| **Error&nbsp;1** | Save Step 2: a retained resource has no portable origin | Return `NotSerializable` before replacing the destination | Add a portable resource or keep the existing file |
| **Error&nbsp;2** | Save Step 3: temporary write or destination rename fails | Return a file error | The previous destination remains; resolve the filesystem problem and retry |
| **Error&nbsp;3** | Load Step 1: the file cannot be read, parsed or validated | Return an error without a Scene | Correct the document; keep the application's active Scene |
| **Error&nbsp;4** | Load Step 2: a referenced path escapes the document directory, a source/sidecar is missing, or a selector cannot be resolved | Return an error without a Scene | Restore the referenced assets or correct the document |
| **Error&nbsp;5** | Load Step 3: Scene reconstruction fails | Discard the candidate Scene and return the error | Keep the application's active Scene and correct the document or resources |

## Outcomes

**Save success.** A complete document replaces the destination and points to its source assets. Scene state remains unchanged.

**Load success.** The application receives a new Scene with saved IDs and state. It can adopt the result without mutating its previous Scene during reconstruction.

**Failure.** Save preserves an existing destination when preparation or publication fails. Load returns no partial Scene and does not require the application to discard its current Scene.

## Related information

- [Scene document and persistence contract](../design/contracts/scene.md#scene-documents-and-application-configuration) defines stored data, versions and portable references.
- [Import adapter contract](../design/contracts/scene.md#import-adapter) defines model path containment and selectors.
- [UC Import and instantiate a static model](import-static-model.md) explains first-time hierarchy instantiation, separate from document restoration.
- [Panda model viewer example](../../examples/application/README.md) documents its startup `--save`/`--load` behavior and application-owned state.
