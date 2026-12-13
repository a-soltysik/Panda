# Product scope

Panda is for C++23 application developers who need Vulkan rendering and control
over when their application submits GPU work. It supports interactive scenes,
custom rendering and visualization of application-owned simulations on Windows
and Linux. The [capability catalog](../features.md) lists the available modules
and points to their contracts and examples.

## Product boundaries

Panda provides a Vulkan engine and composable modules for scenes, tools, asset
import, scene files, CUDA interoperation and small CPU physics. Applications own
their application loop, rendering and compute schedule, simulation algorithm and
simulation state. They choose how often to advance simulation and how to handle
unsupported device capabilities.

Panda is not a general-purpose game engine or editor, a universal graphics API,
or a simulation framework. It does not provide general rigid-body physics, fluid
or vehicle simulation, automatic cross-API fallback, or persistent checkpoints of
GPU-only simulation state. The [capability catalog](../features.md) links to the
contracts that own current behavior and limits.

## Reference code

[Legacy Panda and drip](../../legacy/README.md) remain available for source
inspection. They are outside new targets and ordinary modernization work; removal
requires an accepted replacement and an explicit maintainer request.
