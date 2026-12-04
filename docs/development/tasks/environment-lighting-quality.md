# Environment lighting quality and occlusion

Order, dependencies and status: [plan](../PLAN.md).

## Scope

Improve the accepted [environment lighting and skybox](environment-lighting.md)
path without changing that task's accepted baseline. Keep environment lighting
separate from fallback ambient fill and direct-light shadowing.

Add an environment intensity independent of fallback ambient. It scales diffuse
and specular IBL while leaving direct lights and the independently selected skybox
unchanged. Complete specular IBL with a preintegrated BRDF lookup and
roughness-aware specular occlusion. Add dynamic screen-space AO for local visibility
from the current rendered scene and apply it only to indirect environment lighting.
The Application viewer exposes environment intensity and a runtime screen-space AO
toggle. Turning that toggle off leaves material occlusion maps active.

Screen-space occlusion approximates nearby visible geometry; it does not calculate
full visibility for every direction in an environment map. Ray-traced environment
shadows and baked directional visibility are out of scope.

Paths: built-in material shaders and renderer resources, Scene/RenderView lighting
data, `examples/application`, rendering tests and directly affected documentation.
Specifications: [Rendering path](../../design/contracts/rendering.md#rendering-path),
[built-in materials](../../design/contracts/rendering.md#built-in-materials).

## Acceptance

- Environment intensity independently scales diffuse and specular IBL. At zero,
  environment lighting contributes no surface illumination, while direct lights
  and the selected skybox continue to work. Without an environment, fallback
  ambient fill retains its existing behavior.
- Specular environment response uses the preintegrated BRDF lookup and remains
  stable across dielectric and metallic materials at low and high roughness.
- Dynamic screen-space occlusion darkens nearby contacts and cavities in diffuse
  IBL. Roughness-aware specular occlusion reduces environment reflections in those
  occluded regions. It does not attenuate direct lighting or emission.
- Existing material occlusion textures continue to work together with dynamic
  occlusion without reversing or applying their strength twice.
- The Application viewer can disable dynamic screen-space AO at runtime without
  changing material occlusion maps.
- Window and offscreen rendering use the same environment intensity and occlusion
  behavior. Pixel-level checks cover intensity and a controlled occluder scene.
- Visually inspect the fruit bowl and a simple calibration scene at several
  environment intensities and roughness values; confirm contacts darken without
  creating screen-edge halos or broad false shadows.
- The Application viewer exposes the environment intensity and its changes are
  visible without restarting the application.

Learning: Explain why direct shadow maps do not describe visibility for all
environment directions, how screen-space AO approximates local visibility, and why
specular IBL requires BRDF integration. See [Filament's lighting reference](https://google.github.io/filament/Filament.md)
and [GPU Gems: Ambient Occlusion](https://developer.nvidia.com/gpugems/gpugems/part-iii-materials/chapter-17-ambient-occlusion).

## Verification

- Windows `msvc-quality` build, interface-header checks and format checks passed.
- Windows CUDA analysis passed; Clang reports that the installed CUDA version is newer than its partially supported
  version 12.9.
- Windows `msvc-fast` build and CTest passed: 840/840 tests; 5 skipped.
- Linux `gcc-quality` build, interface-header checks and format checks passed.
- Linux CUDA analysis passed.
- Linux `gcc-fast` build and CTest passed: 840/840 tests; 8 skipped.
- The Linux `gcc-coverage` lavapipe benchmark smoke passed under Xvfb; repeating it with the Khronos validation layer
  produced no Vulkan validation errors.
- `python .agents/skills/panda-project-maintenance/scripts/check_docs.py`: 94 Markdown files and the task queue checked;
  no structural errors.
- Windows and Linux `docs-checks`: 47 diagrams in 102 Markdown files passed. Linux public API docs generated.
- The fruit-bowl scene was inspected with screen-space AO enabled and disabled; its hard contact shadow remained when
  AO was disabled, identifying it as direct-light shadowing. The right-side panel width and collapse behavior were
  visually checked. A later viewer capture showed the FPS overlay at 641.9 FPS; this is one reading, not a benchmark.

The maintainer accepted this task. The calibration scene at several environment intensities and roughness values and
the ImGui ID warning after the scope fix were not visually rechecked. The learning handoff remains unconfirmed.
