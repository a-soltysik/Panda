# Static asset import

Order, dependencies and status: [plan](../PLAN.md).

## Scope

Add optional Assimp adapter for accepted static glTF/GLB, OBJ, FBX, STL and PLY subsets with bounded paths and warnings.

Non-goal: No animation, streaming or complete Assimp-format guarantee.

Interface: blocking import, scene instantiation and structured import warnings;
choose public names and signatures during implementation. Expose source
selectors for imported resources so the application can fill
`SceneAssets` during scene reconstruction.

Paths: `../../../include/core/panda`, `src/import/`, `tests/import/` and directly affected documentation.
Specifications: [Import adapter](../../design/contracts/scene.md#import-adapter), [materials](../../design/contracts/rendering.md#materials-faces-and-output), [dependencies](../../design/package-and-toolchain.md#dependency-boundary).

## Acceptance

Representative fixture imports, strict warning failures, material/culling captures and CPU-data retention check.
For glTF, preserve the sampler's filter and wrap modes. Generate mips from the
base image when the imported minification filter uses mipmaps.

Restore an edited scene referencing two meshes from one GLB. Import the
file once, select the handles by their stored source selectors, and preserve
scene object IDs, transforms and material edits.

Learning: Explain why one source image can need separate color/data texture interpretations.
