# Environment lighting and skybox

Order, dependencies and status: [plan](../PLAN.md).

## Scope

Add opt-in image-based lighting (IBL) to built-in Lit materials for v1. Accept
two linear HDR cubemaps per scene: one stores diffuse irradiance; the other
stores specular radiance filtered by roughness across mip levels. The optional
`Panda::Import` module loads a Radiance HDR equirectangular image from a bounded
asset root and prepares its sharp skybox, diffuse irradiance and specular source
maps. It creates and uploads those maps through Engine resource APIs. Applications
that already have cubemaps can continue to create and upload them through the
lower-level resource API. `Scene` retains environment handles and copies them into
each `RenderView` snapshot. Direct renderer users can still set the same fields
on `RenderView`.

Accept a separate optional application-supplied linear HDR cubemap as the visible
skybox. Its unfiltered source radiance represents the background. `Scene` retains
this skybox independently from IBL; both can be enabled or cleared separately.
Direct renderer users can set the skybox on `RenderView`. Reuse the cubemap upload
and resource-lifetime rules for the background.

When an environment is supplied, its diffuse contribution replaces the simple
ambient term and its reflections contribute alongside direct lighting and
shadows. Views without an environment retain the current lighting behavior.

Specifications: [Rendering path](../../design/contracts/rendering.md#rendering-path),
[built-in materials](../../design/contracts/rendering.md#built-in-materials).

## Acceptance

- Use one fixed environment fixture to show diffuse illumination in the
  absence of direct lights. Verify that a smooth metal reflects a bright
  feature more sharply than a rough metal and check diffuse response on a
  dielectric.
- Reject incomplete or incompatible cubemaps before submission. Retain the
  environment resources while a submitted frame uses them.
- Verify the same environment response in window and offscreen output.
- Verify that a scene without an environment still uses the existing ambient
  and direct-light behavior.
- Verify skybox-only, IBL-only, combined and solid-background views. Check
  that camera rotation changes the visible sky, camera translation leaves it
  fixed, and foreground geometry occludes it.
- Verify `Scene::createRenderView()` copies the Scene environment and skybox into
  snapshots, and later Scene changes do not alter an existing snapshot.
- Compare window and offscreen output using the same view and skybox. Verify
  color encoding, one tone-mapping operation, and skybox handle validation
  and retention through frame completion.
- Verify the internal specular filter preserves mip zero, creates a full roughness
  chain in RGBA16F, samples across face edges, and rejects invalid input without
  modifying caller data.
- Verify `TextureMipPolicy::GenerateSpecularEnvironment` accepts six standard
  mip-0 face writes, generates every roughness mip with the configured sample
  count, rejects duplicate or incomplete faces, and permits retry after an
  incomplete submission.

Learning: Compare how the same environment affects a smooth metal and a rough
dielectric. [LearnOpenGL's cubemap chapter](https://learnopengl.com/Advanced-OpenGL/Cubemaps)
explains skybox sampling; [Filament's IBL section](https://google.github.io/filament/Filament.md)
explains environment lighting and prefiltered reflections.

## Current implementation

`Texture` supports square RGBA16F cubemaps with Vulkan cube views. Upload batches
accept one complete face per layer and mip, and reject duplicate or incomplete
subresources before submission. `TextureMipPolicy::GenerateSpecularEnvironment`
accepts six base-level face writes and uses
`TextureDesc::specularEnvironmentSamplesPerTexel` to run the internal GGX prefilter
when the set is complete; ordinary 2D `TextureMipPolicy::Generate` retains box
downsampling for RGBA8/BGRA8 UNORM and sRGB formats, and rejects unsupported
formats at texture creation. `Scene::setEnvironment()` and `Scene::setSkybox()` retain independent
scene-wide resource handles, which `SceneRenderViewBuilder` copies into each
`RenderView`. Direct `RenderView` callers can still supply them manually. Render
submission validates uploaded, same-Engine diffuse, specular and skybox maps.
Built-in Lit pipelines
bind them through frame descriptors; diffuse irradiance replaces simple ambient,
and the specular map uses reflection direction and roughness-selected mips.
Frame slots retain both maps until their submitted work completes.
`RenderView::skybox` independently validates and retains an uploaded same-Engine
RGBA16F cubemap. Its fullscreen triangle samples source mip 0 using camera
orientation, ignores camera translation, and draws before geometry through both
window and offscreen renderers. It shares the built-in ACES tone curve and output
encoding. Offscreen and window capture tests cover environment response, skybox
rotation, translation, geometry occlusion, output encoding, compatibility,
lifetime, and unchanged behavior without an environment. Scene mesh instances copy
built-in material values into each render snapshot. `scene_demo` uses the sharpest
specular mip as its visible background and smooth metal materials on the neutral
sphere and gray ground to show the colored reflections. `scene_demo` uploads six
procedural HDR base faces through the ordinary region-writing API and lets the
texture policy generate the specular roughness mips. `Importer::loadEnvironment()`
reads a Radiance HDR equirectangular image beneath an explicit asset root, projects
it into a sharp 1024-pixel skybox cubemap and a specular source cubemap, computes
diffuse irradiance, uploads the three maps and waits for completion. The core
resource API stays source-file agnostic; applications can opt into this file
import behavior through `Panda::Import`. Import owns bounded file access and HDR
decoding. Core owns the private equirectangular projection, diffuse irradiance and
specular filtering pipeline, so cube-face orientation and RGBA16F packing have
one implementation and Core has no image-codec dependency.

## Verification

- Windows: MSVC 19.51.36260.0, CMake 4.4.2 and ccache 4.13.6 (`disable=false`).
  The `msvc-quality` and `msvc-fast` builds passed, as did
  `all_verify_interface_header_sets` and `panda_format_checks`. The Windows CUDA
  analysis preset passed. `ctest --preset msvc-fast --output-on-failure` passed
  812 tests; 5 of the 817 registered tests were skipped: 2 output-device failure
  cases and 3 non-coherent-memory cases.
- Linux: the `gcc-quality` and `gcc-fast` builds passed, as did
  `all_verify_interface_header_sets`, `panda_format_checks` and the CUDA analysis
  preset. `ctest --preset gcc-fast` passed 809 tests; 8 of the 817 registered
  tests were skipped for CUDA interop/handoff and non-coherent memory.
- `check_docs.py` checked 93 Markdown files and the task queue without structural
  errors. `git diff --check` passed.
- The application window was launched, but UI capture returned a black frame,
  so the updated scene was not visually verified.
