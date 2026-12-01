# Static asset import

Order, dependencies and status: [plan](../PLAN.md).

## Scope

Use the default formats enabled by Assimp, with bounded paths and warnings
for content Panda cannot represent. Verify static glTF/GLB, OBJ, FBX, STL and PLY.

Non-goal: No animation, streaming or complete Assimp-format guarantee.

Interface: `Importer::loadModel()` performs blocking model import;
`ImportedAsset` exposes source selectors and structured warnings, and
`ImportedAsset::instantiate()` registers materials and creates scene entities.
Persistence uses the selectors to match saved keys to imported resources.

Paths: `../../../include/import`, `src/import/`, import unit/system tests and
directly affected documentation.
Specifications: [Import adapter](../../design/contracts/scene.md#import-adapter), [materials](../../design/contracts/rendering.md#materials-faces-and-output), [dependencies](../../design/package-and-toolchain.md#dependency-boundary).

## Acceptance

Representative fixture imports, strict warning failures, material/culling captures and CPU-data retention check.
For glTF, preserve the sampler's filter and wrap modes. Generate mips from the
base image when the imported minification filter uses mipmaps.

Restore an edited scene referencing two meshes from one GLB. Import the
file once, select the handles by their stored source selectors, and preserve
scene object IDs, transforms and material edits.

The system suite checks distinct minification, magnification and wrap settings
for two textures sharing one source image. It also checks mip allocation,
optional CPU mesh retention and strict rejection of a missing texture.

## Current verification

- The system suite imports one-triangle FBX, STL and PLY fixtures through the
  public `Importer::loadModel()` API and checks retained CPU geometry. Existing
  fixtures cover glTF/GLB and OBJ.
- A Vulkan readback test imports a glTF `doubleSided` material, verifies it renders
  from both sides, then verifies front-face culling removes one side.
- On 2026-12-01, Windows `msvc-quality`, isolated public-header and format checks,
  CUDA analysis, and the complete `msvc-fast` suite passed (821 tests, 5 skips).
  Linux `gcc-quality`, isolated public-header and format checks, CUDA analysis, and
  the complete `gcc-fast` suite passed (821 tests, 8 skips). Skips were the
  environment-dependent disk, noncoherent-memory and CUDA scenarios.
- `check_docs.py` passed for 93 Markdown files, `docs-checks` validated 46 diagrams,
  and Linux `gcc-docs` generated the public API documentation.
- The task is accepted.

Learning: Explain why one source image can need separate color/data texture interpretations.
