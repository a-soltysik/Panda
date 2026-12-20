# Examples

Each example is a small, runnable demonstration. Start with **Minimal frame**
for the smallest windowed render, then use **First frame** for geometry,
resource upload and a fuller scene. Explore the interactive **Application** and
the focused feature demos afterward.
Configure and build from the repository root with Windows `msvc-development`
or Linux `gcc-development`; each page names its target. These presets build
examples with CUDA disabled. The compute example uses Vulkan by default and
documents its optional CUDA backend separately.

| Order | Example | What it shows |
|---:|---|---|
| 1 | [Minimal frame](minimal_frame/README.md) | A background-only view rendered and presented once |
| 2 | [First frame](simple_scene/README.md) | One textured cube from mesh upload to a window frame |
| 3 | [Application](application/README.md) | An interactive scene studio with a live inspector |
| 4 | [Scene hierarchy](scene_hierarchy/README.md) | Local transforms and a moving parent-child sculpture |
| 5 | [Custom shaders](custom_shaders/README.md) | A time-driven gyroid shader on one object |
| 6 | [Compute](compute/README.md) | GPU particle updates shared with a procedural draw |
| 7 | [Physics](physics/README.md) | Fixed-step CPU physics bound to a Scene |
| 8 | [Offscreen rendering](offscreen_rendering/README.md) | A single completed render saved as PNG without a window |

The focused demos use Panda's public APIs and do not depend on one another.
Feature details and contracts that are not the subject of a runnable example
remain in [the documentation index](../docs/README.md).
