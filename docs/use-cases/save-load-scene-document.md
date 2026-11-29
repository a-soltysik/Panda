# Save and load a scene document

## Goal and boundary

Save an editable scene alongside application data and reconstruct it later.
**Scene** owns the conversion between live state and `SceneDocument`.
**The application** owns the file format and chooses how to find or create
referenced assets.

## Main flow

1. **Export.** Call `Scene::exportDocument()` to get a document and its
   referenced asset handles. Scene assigns IDs and reuses them for resources
   it already knows. Use `Scene::toDocument()` when only the document is needed.
2. **Write.** Match the returned handles to their origins. Store the scene
   and the origins indexed by its asset IDs in the application file.
3. **Prepare resources.** On load, read the file, create or retrieve the
   referenced resources and put their saved IDs and ready handles in a
   `SceneAssets` list. For a scene containing only values, omit the list.
4. **Reconstruct.** Call `Scene::fromDocument` and use the new scene once it
   has validated the values, hierarchy and resource references.

```mermaid
sequenceDiagram
    participant App as Application
    participant Scene as Panda Scene
    participant File as Application file
    participant Source as Asset source
    App->>Scene: Step 1 - exportDocument()
    Scene-->>App: Document and ID to handle pairs
    App->>File: Step 2 - Write document and origins by ID
    App->>File: Step 3 - Read application document
    File-->>App: Scene document and origins
    App->>Source: Prepare resources from saved origins
    Source-->>App: Ready handles
    App->>Scene: Step 4 - fromDocument(document, assets)
    Scene-->>App: New Scene with preserved IDs
```

## Planned path for imported models

A GLB may contain separate body and wheel meshes, with several objects using
the same wheel mesh. Save the relative model path and the source selector for
each mesh ID. On reload, import the GLB once, match both selectors to its
returned handles, then pass those handles under the saved IDs. Build the
objects from the saved scene so edits to position, hierarchy and shared
materials survive. Textures also need selectors that preserve usage and
sampler choices. When a source selector no longer matches, report that origin
to the user before reconstructing the scene.

## Variants and errors

|                  | Point and condition | Response |
| ---------------- | ------------------- | -------- |
| **Error&nbsp;1** | Step 1: a material has application shader bindings | Export returns `NotSerializable`. The application owns persistence of those bindings. |
| **Error&nbsp;2** | Step 3: an origin is unavailable | The application reports which origin failed and can retry after it is restored. |
| **Error&nbsp;3** | Step 4: a resource is missing or has the wrong kind | The factory reports the document field and its asset ID. It publishes no scene. |

Stable IDs survive reconstruction. Resolve old object selections by saved
`ObjectId` against the new scene.

## Related information

- [Scene document contract](../design/contracts/scene.md#scene-documents-and-application-configuration)
  defines resource identity, lifetime and format ownership.
- [Static asset import](../development/tasks/asset-import.md) defines the
  upcoming GLB walkthrough and its acceptance criteria.
- [Example application](../../examples/application/README.md) shows the
  file flow with a cube generated in code.
