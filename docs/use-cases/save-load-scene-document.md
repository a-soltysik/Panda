# Save and load a scene document

An application saves an editable scene with imported models. Another application
opens the scene with a compatible Panda build and the model files.

## Main flow

1. **Import.** Call `Importer::loadModel` and instantiate the result in the Scene.
   Instantiation registers the model materials and assigns their IDs to the meshes.
   Each imported handle retains its source path and selector.
2. **Save.** Call `saveScene`. It writes the editable scene and relative asset
   references, then replaces the destination.
3. **Open.** Call `loadScene` with the destination Engine. It resolves paths
   beneath the scene directory and imports each referenced model once.
4. **Use the scene.** Replace the active scene after the new one is ready.
   Recover saved selections through `ObjectId`.

```mermaid
sequenceDiagram
    participant App as Application
    participant IO as Panda SceneFileIO
    participant Import as Panda Import
    participant Scene as Panda Scene
    App->>Import: Step 1 - Import a model
    Import-->>App: Handles and hierarchy
    App->>Scene: Instantiate the model and register its materials
    App->>IO: Step 2 - saveScene
    IO->>Scene: Read scene values and handles
    IO-->>App: File replaced
    App->>IO: Step 3 - loadScene
    IO->>Import: Load each model once
    Import-->>IO: Resources with source selectors
    IO->>Scene: Reconstruct the saved scene
    IO-->>App: New Scene
    App->>App: Step 4 - Adopt the scene
```

## Variants and errors

| Point and condition | Response |
| --- | --- |
| Step 2: A resource has no portable origin | Save reports the asset and preserves the existing file. |
| Step 3: A reference is missing or invalid | Open reports the reference and publishes no scene. |

## Related information

- [Scene persistence contract](../design/contracts/scene.md#scene-documents-and-application-configuration)
- [Example application](../../examples/application/README.md)
