# Environment lighting quality and occlusion

Order, dependencies and status: [plan](../PLAN.md).

## Scope

Improve the accepted [environment lighting and skybox](environment-lighting.md)
path without changing that task's accepted baseline. Keep environment lighting
separate from fallback ambient fill and direct-light shadowing.

Current limitation: with an environment active, the Lit shader does not use the
fallback ambient intensity. Direct shadow maps do not occlude IBL, and the only
current indirect occlusion is the material occlusion texture. Specular IBL samples
prefiltered radiance without a preintegrated BRDF lookup.

- Add an environment intensity independent of fallback ambient. It scales both
  diffuse and specular IBL, while leaving direct lights and the independently
  selected skybox unchanged. Expose it in the `examples/application` viewer.
- Complete specular IBL with a preintegrated BRDF lookup and roughness-aware
  specular occlusion, so the prefiltered radiance is evaluated with the material
  BRDF and occluded reflections do not wash out cavities.
- Add dynamic screen-space ambient occlusion for local visibility from the current
  rendered scene. Apply it to indirect environment lighting, including diffuse
  IBL, and combine it with roughness-aware specular occlusion. Preserve direct
  lighting, emissive materials and the skybox.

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
