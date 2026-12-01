# Scene documents and application persistence

Order, dependencies and status: [plan](../PLAN.md).

## Scope

Provide portable UTF-8 JSON files through the optional `Panda::SceneFileIO`
module. Keep Scene usable without file or model dependencies. Resolve source
references through the same importer used to insert models.

Specifications: [Scene persistence boundary](../../design/contracts/scene.md#persistence-boundary).

## Acceptance

- Round-trip imported resource sharing, object identity, hierarchy and edited materials.
- Expose object components and registered material assignments through the public scene snapshot.
- Open OBJ and GLB model references through the same importer, including textures.
- Reject missing or unportable sources, preserving the previous file on save errors.
- Keep Scene buildable without Import and SceneFileIO.

## Current verification

- Windows `msvc-quality` and Ubuntu in WSL `gcc-quality` built all targets with
  Import and SceneFileIO enabled and verified public headers in isolation.
  The latest complete CTest runs contained 817 tests on each platform: 812 passed
  and 5 were skipped on Windows; 809 passed and 8 were skipped in WSL. Both
  quality builds, public-header checks and formatting checks passed.
- The scene file suite opened a GLB with two meshes and an embedded texture,
  round-tripped hierarchy, object IDs and material edits, restored an OBJ with
  MTL and PNG sidecars, rejected missing sources and preserved an existing file
  after a failed save.
- Scene tests reject unknown material IDs without changing the mesh, read the
  material assignment from a snapshot and preserve the default appearance of
  meshes in earlier files that had no material ID.
- A separate Windows configuration selected Scene with Import and SceneFileIO
  disabled. It configured without Assimp or nlohmann/json.
- The latest documentation checker validated 93 Markdown files and the task
  queue without structural errors.

Learning: Follow an OBJ and its material texture from import to a scene file
and back to a new renderable scene.
