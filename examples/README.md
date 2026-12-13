# Examples

Each example is a small, runnable demonstration. Start with the first two, then
pick one by feature. Configure and build from the repository root with the
Windows `msvc-development` or Linux `gcc-development` preset; each example page
names its target. These presets build examples with CUDA disabled. The compute
example uses the fast preset to include its optional CUDA backend; its page lists
the required CUDA tools.

| Example                                                  | What it shows                                                                 |
|----------------------------------------------------------|-------------------------------------------------------------------------------|
| [Application](application/README.md)                     | Interactive scene editing, input, UI, assets and rendering                    |
| [Simple scene](simple_scene/README.md)                   | The shortest direct render path                                               |
| [Scene hierarchy](scene_demo/README.md)                  | Scene objects and render-view creation                                        |
| [Custom shaders](custom_shaders/README.md)               | Application-owned camera and material shaders                                 |
| [Custom shader shadows](custom_shader_shadows/README.md) | Custom camera and shadow shader stages                                        |
| [Offscreen rendering](offscreen_rendering/README.md)     | Render a view to an image and read pixels on the CPU                          |
| [Selectable compute backend](compute/README.md)          | Shared application flow with Vulkan or optional CUDA updates before rendering |
| [CPU physics prototype](physics/README.md)                | Fixed-step sphere contacts, kinematic motion and optional Scene binding        |
| [Buffer allocation](buffer_allocation/README.md)         | Buffer usage, allocation and upload                                           |
| [Error handling](error_handling/README.md)               | Panda result handling and diagnostics                                         |
| [GPU particles](gpu_particles/README.md)                 | A larger GPU-driven rendering example                                         |

The [compute example](compute/README.md) selects Vulkan or optional CUDA at runtime.
Both implementations upload CPU particle state, update the same storage buffer, and
render it live in a window. A system test covers CPU image readback.

The [physics example](physics/README.md) uses the CPU-only `Panda::Physics` target
and binds selected bodies to a render `Scene` through `Panda::PhysicsScene`.
