# Architecture

This is the accepted design. [The plan](../development/PLAN.md) records
implementation progress and maintainer acceptance. Core rendering, the optional
scene and window modules, and CUDA external-buffer import and ordered handoff
are implemented.

## Modules and responsibilities

| Target               | Owns                                                                                                                   | Must not require                                |
|----------------------|------------------------------------------------------------------------------------------------------------------------|-------------------------------------------------|
| `Panda::Panda`       | Vulkan context/resources, mesh and shape data, renderer, CPU math, stopwatch, environment-map processing, opt-in ImGui | Scene, CUDA, importers, Tools, Window, physics  |
| `Panda::Scene`       | Optional prototype scene, identity, transforms and renderer-input preparation                                          | GUI, CUDA, physics, application ECS             |
| `Panda::SceneFileIO` | Portable scene files and restoration through Scene and Import                                                          | Tools, CUDA, physics                            |
| `Panda::Import`      | File-format adapters and resource creation from imported data                                                          | Tools, CUDA, physics                            |
| `Panda::Tools`       | Scene-independent camera-navigation and spatial-debug utilities                                                        | Scene, Window, importers, CUDA, physics         |
| `Panda::Window`      | Optional GLFW window and platform input hooks                                                                          | Scene, CUDA, physics                            |
| `Panda::Cuda`        | Optional CUDA device matching, external-buffer import and ordered handoff                                              | Application solver code and simulation schedule |
| `Panda::Physics`     | Restricted CPU physics and scene adapter                                                                               | CUDA, importers, tools                          |
| `Panda::All`         | Interface aggregation of production targets enabled by the configuration                                               | Enabling modules or discovering dependencies    |

Common errors, diagnostics and shared value types live in the internal `panda_base`
library. Public modules bring it in transitively; it is not a separately selectable
target and is not part of `Panda::All`. Core owns the mesh payload, vertex layout,
shape generators and CPU math. These features share one public target; shape
generators live in `src/core/geometry`. Scene uses Core math, while the other
add-ons depend on Core. `Panda::All` is only an application convenience; internal
libraries link their specific dependencies. Split internal targets only for a
concrete ownership or compilation responsibility. The
[package specification](package-and-toolchain.md) owns public headers,
dependency selection and build switches.

`Panda::Panda` owns the optional ImGui context and renderer overlay when the
application enables the feature. `Panda::Window` supplies platform input through
`WindowSurface`; Core does not depend on GLFW. `Panda::Tools` utilities accept
poses and render views directly, without owning Scene or application lifecycle.
Applications own editor panels and apply their edits at an update boundary. A
headless Engine can render the same ImGui frame to an offscreen target without
platform input.

## Frame flow

1. Poll input and collect UI/application intents.
2. Apply application updates and any optional scene edits or physics steps.
3. Prepare render data from application state or an optional scene and retain
   the resources needed by the view.
4. The application may request explicit GPU work using its chosen simulation
   schedule.
5. Render shadow and camera passes, then present or read back an explicit
   offscreen target.
6. Reclaim completed work.

## Detailed specifications

[Resources](contracts/resources.md) owns resource lifetimes, allocation, uploads,
synchronization and failure boundaries. [Scene](contracts/scene.md) owns
entities, transforms, persistence, import and tools. [Rendering](contracts/rendering.md)
owns materials, lighting, shader ABI and draw behavior. [Compute](contracts/compute.md)
defines application-submitted work and external-buffer handoff. [Physics](contracts/physics.md)
defines the optional CPU prototype model. [Quality](../development/quality.md)
defines recurring verification evidence.

Reference code in [legacy](../../legacy/README.md) supplies examples, not
compatibility constraints or runtime dependencies. Reuse an idea only after
checking its contract.
