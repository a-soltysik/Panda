# Examples

Each example is a small, runnable demonstration. Start with **First frame**,
then explore the interactive **Application** and the focused feature demos.
Configure and build from the repository root with Windows `msvc-development`
or Linux `gcc-development`; each page names its target. These presets build
examples with CUDA disabled. The compute example uses Vulkan by default and
documents its optional CUDA backend separately.

| Order | Example | What it shows |
|---:|---|---|
| 1 | [First frame](simple_scene/README.md) | One textured cube from mesh upload to a window frame |
| 2 | [Application](application/README.md) | An interactive scene studio with a live inspector |
| 3 | [Scene hierarchy](scene_hierarchy/README.md) | Local transforms and a moving parent-child sculpture |
| 4 | [Custom shaders](custom_shaders/README.md) | A time-driven gyroid shader on one object |
| 5 | [Compute](compute/README.md) | GPU particle updates shared with a procedural draw |
| 6 | [Physics](physics/README.md) | Fixed-step CPU physics bound to a Scene |
| 7 | [Offscreen rendering](offscreen_rendering/README.md) | A single completed render saved as PNG without a window |

The focused demos use Panda's public APIs and do not depend on one another.
Feature details and contracts that are not the subject of a runnable example
remain in [the documentation index](../docs/README.md).
