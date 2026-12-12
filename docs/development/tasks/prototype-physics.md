# Prototype physics

Order, dependencies and status: [plan](../PLAN.md).

## Scope

Implement the approved sphere/box/plane model, fixed stepping, filters, contacts and optional Scene binding.

Non-goal: No general rigid-body engine, joints or CCD.

Interface: PhysicsWorld/Body/Contact operations and optional Scene binding.

Paths: `include/physics/`, `src/physics/`, `tests/cases/unit/physics/`, `examples/physics/` and directly affected
documentation.
Specifications: [Physics](../../design/contracts/physics.md), [transforms](../../design/contracts/scene.md#transforms-and-camera-conventions).

## Acceptance

CPU-only shape/contact/filter/teleport/kinematic tests, deletion/scale rejection and
a small visual example that shows normal dynamic motion, collisions and moving
kinematic bodies. Keep extreme high-speed tunneling cases in CPU tests.

## Current implementation

`Panda::Physics` is a standalone CPU target with generation-aware body handles,
fixed stepping, sphere contacts, filters and a bounded sequential impulse solver.
Application integrations use the public `PhysicsWorld` operations directly, without
depending on `Panda::Scene`.
`Panda::PhysicsScene` is a separate optional adapter that binds root, identity-scale
Scene entities and publishes dynamic and kinematic poses. The `physics_demo` example
shows a clock-style pendulum hammer made from kinematic box handle and head, pushing
48 colored dynamic spheres toward a static end stop. An explicit
`FixedStepAccumulator` uses the project's Stopwatch and runs up to five callbacks
per frame while retaining fractional and overdue time.
The demo enables directional shadows with the default 0.02 m receiver normal
offset; the visual check shows smooth sphere surfaces and ground contact shadows.
Dynamic render-pose edits must use an explicit teleport; bound static pose changes
use explicit reconfiguration.

The module reports discrete overlap contacts after each step. It does not provide
continuous collision detection or dynamic rotation; a CPU unit test covers a fast
sphere that crosses a plane between steps.

## Current verification

Windows `msvc-fast` full build and CTest completed with zero failures (864 tests
registered; 5 skipped: two output-device failure cases and three unavailable
noncoherent-memory cases). The synchronized WSL `gcc-fast` full build and CTest
also completed with zero failures (864 tests registered; 8 skipped: unavailable
CUDA interop/handoff and noncoherent-memory capabilities). `check_docs.py` checked
96 Markdown files and the task queue with no structural errors; `docs-checks`
accepted 49 Mermaid diagrams in 106 files.

The Windows example was visually inspected with directional shadows enabled. The
default 0.02 m receiver normal offset removes visible bands on the sphere surfaces
while retaining contact shadows on the ground. Successive frames show the kinematic
pendulum head striking the dense sphere pool and pushing spheres toward the end stop.
Quality profiles and RenderDoc captures for spot and point lights were not run for
this change.

Learning: Explain pose authority and why a faster sphere can tunnel.
