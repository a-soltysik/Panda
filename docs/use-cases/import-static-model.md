# Import and instantiate a static model

## Goal and boundary

An application imports a model beneath an asset root and adds its supported static content to a `Scene`. The flow starts with a live `Engine`, a root directory and a relative model path; it ends with a complete `ImportedInstance` or an error. `Importer::loadModel()` reads and uploads the asset. `ImportedAsset::instantiate()` registers its materials and builds the source node hierarchy in the target Scene.

This path imports static mesh content. The importer reports unsupported or omitted features; see the [import contract](../design/contracts/scene.md#import-adapter) for the checked format subset and feature limits.

## Preconditions

1. A live `Engine` owns resources used by the import.
2. The model file and any referenced sidecars are available beneath the supplied asset root.
3. The target `Scene` exists; an optional parent belongs to that Scene and is alive.

## Main flow

1. **Resolve and read the asset.** The application calls `Importer::loadModel(engine, assetRoot, relativeSource, options)`. Panda requires a relative source file beneath the root and resolves referenced textures and other sidecars relative to the model directory while keeping them under the same root.
2. **Prepare the imported asset.** Assimp produces a node tree with local transforms, mesh selectors, materials and texture selectors. Panda converts supported static content, uploads its meshes and textures, and returns their handles with source origins and any warnings.
3. **Build the Scene instance.** The application calls `ImportedAsset::instantiate(scene, parent)`. Panda registers the imported materials, creates the entity hierarchy and attaches each mesh to its material.
4. **Publish the instance.** On success, the Scene contains the complete imported tree and the application receives its root and selector mappings.

```mermaid
sequenceDiagram
    participant A as Application
    participant I as Importer
    participant F as Asset files
    participant E as Engine resources
    participant S as Scene
    A->>I: Step 1 - loadModel(engine, assetRoot, relativeSource, options)
    I->>F: Resolve source and sidecars beneath assetRoot
    F-->>I: Model and referenced files
    I->>E: Step 2 - Upload converted meshes and textures
    E-->>I: Resource handles with source origins
    I-->>A: Step 2 - ImportedAsset and warnings
    A->>S: Step 3 - instantiate(scene, parent)
    S->>S: Register materials and build a candidate hierarchy
    S-->>A: Step 4 - ImportedInstance or Error
```

## Notes

**Supported content.** The source hierarchy and static mesh transforms are retained. The importer does not reproduce animation, skinning, morph targets, source cameras or source lights. A default import returns supported content with warnings for omitted or lossy features; `ImportOptions::strict` rejects any such warning.

**Publication guarantee.** Instantiation builds a candidate Scene state and publishes it only after the complete hierarchy and all material assignments succeed. A failed instance does not leave a partial model in the target Scene.

**Resource lifetime.** Imported handles retain GPU resources and their source selectors. Keep the originating Engine alive until the ImportedAsset and every Scene or render snapshot retaining its handles have been released. The scene-file workflow uses these origins to write portable references; it does not instantiate the source model hierarchy when restoring saved Scene objects.

## Variants and errors

|                    | Point and condition | Response | Resulting state and next action |
|--------------------|---------------------|----------|---------------------------------|
| **Variant&nbsp;1** | Step 2: the default import encounters unsupported or lossy content | Return supported content and structured warnings | Review the warnings; use strict mode if omissions are unacceptable |
| **Error&nbsp;1** | Step 1: the source or a sidecar is missing, invalid or outside the asset root | Return an import error | Correct the asset root or keep referenced files beneath it |
| **Error&nbsp;2** | Step 2: strict mode finds a warning, or resource conversion/upload fails | Return an error without an ImportedAsset | Correct the source or use default mode when its warnings are acceptable |
| **Error&nbsp;3** | Step 3: the parent is not alive in the target Scene, or hierarchy creation fails | Return an error and discard the candidate Scene state | Keep the prior Scene and correct the parent or source hierarchy |

## Outcomes

**Success.** The application receives a complete hierarchy of supported static content, material IDs and selector mappings. It can edit the imported objects through Scene APIs or render a prepared Scene snapshot.

**Failure.** No partial ImportedInstance is published. A failed operation returns an error; already-created temporary resource handles are released with their owners.

## Related information

- [Import adapter contract](../design/contracts/scene.md#import-adapter) defines path containment, tested formats, supported material content and warning behavior.
- [UC Use the Panda Scene Studio](application-model-viewer.md) shows a higher-level application that imports a requested model while editing a Scene.
- [UC Save and load a scene document](save-load-scene-document.md) explains how source selectors become portable document references.
- [Panda Scene Studio example](../../examples/application/README.md) documents the example's model paths and command-line options.
