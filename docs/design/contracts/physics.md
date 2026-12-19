# Prototype physics contract

Contract for the optional CPU prototype physics module.

## Purpose

This optional CPU module provides quick prototyping, like the primitive and GUI
tools. It is not a general game-physics engine and does not replace a specialized
physics library in applications that need one.

Implement the deliberately small scope within Panda. Do not add Jolt, PhysX, or
another general-purpose physics dependency to satisfy this module. Applications
remain free to integrate such libraries independently.

## Supported model and limits

| Body      | Shapes             | Authority                                                                               |
|-----------|--------------------|-----------------------------------------------------------------------------------------|
| Dynamic   | Sphere             | Physics advances linear motion; application uses forces, impulses, or explicit teleport |
| Static    | Sphere, box, plane | Fixed collider pose                                                                     |
| Kinematic | Sphere, box        | Application supplies target motion/pose                                                 |

Support dynamic sphere versus sphere, box, and plane contacts, including dynamic
sphere-sphere pairs. Provide gravity, linear velocity, force, impulse, penetration
correction, basic restitution, and sliding friction.

Do not implement general dynamic rotation, torques, physical rolling, tumbling
boxes, robust stacking, joints, vehicles, mesh colliders, or continuous collision
detection. Kinematic boxes may rotate because their motion is prescribed; contact
response needs the appropriate surface velocity at the contact, not a dynamic
angular-inertia solver.

## Scene integration and stepping

Collider shape is explicit and independent from a visual mesh. A render transform
must not silently become an arbitrary supported collider shape.

Dynamic bodies publish their simulated position to the scene. Manual repositioning
uses an explicit teleport operation. Kinematic bodies receive application target
poses. Static bodies remain static unless explicitly reconfigured. Do not let GUI
and physics alternately overwrite the same authoritative state within one step.

Use a configurable fixed simulation time step, defaulting to 1/60 second, and
default gravity (0,-9.81,0) m/s², independent of rendering frequency. The application
calls `PhysicsWorld::update(elapsed, prepareStep)` with finite nonnegative
`std::chrono::duration<double>` time. Its default period is seconds. The world stores pending
seconds as a double. The solver interval is a `std::chrono::duration<float>` set by
`setFixedTimeStep` between updates.
Changing it preserves pending seconds. Each update runs at most five ticks by
default, configurable with `setMaximumStepsPerUpdate`. The optional synchronous
callback performs one complete world step, directly or through an application
adapter such as `SceneBinding`. It receives no time argument. Applications that
need the fixed interval can query `getFixedTimeStep`.
The world has no scene registration or scene dependency. A callback error before
commit leaves the tick pending. A committed tick is consumed even if the callback
reports a post-commit publication error. Exceptions become `BackendFailure`.
Earlier ticks and callback edits remain in effect. Recursive stepping and clock
changes during an update return `InvalidArgument`.

`PhysicsWorld::step()` advances one tick independently of the backlog. Both paths
advance the simulation only on commit. An update consumes the interval when the
callback commits a step, even if later Scene publication fails and returns an
error. Repair any partially synchronized scene before continuing. More substeps
may reduce tunneling
but are not a CCD guarantee. Cross-platform bitwise determinism is not promised.

Optional debug visualization shows collider shapes through the tools/primitives
layer without making tools a physics dependency.

The module has no Vulkan or CUDA dependency. A move-only world provides
generation-aware body handles and checked main-thread operations to add and remove
bodies, apply forces and impulses, set kinematic targets, teleport and step.
Contact data is borrowed until the next non-const world call or destruction.
During a pause, restart the clock baseline before resuming. Use
`resetPendingTime()` to discard backlog without changing current body state.
At render rates above the physics rate,
some frames reuse the latest Scene pose; no interpolation is performed. Reject
nonpositive or nonfinite dt, mass, radius or half extents, and invalid poses. Only `update` accumulates time. Rendering never advances physics.

Shape dimensions are physical meters independent of a visual mesh. Dynamic sphere
has positive mass, linear velocity and fixed orientation. Static sphere/box/plane and
kinematic sphere/box have explicit world poses; a plane is specified directly by a
world-space unit normal and signed offset. Boxes are oriented but only
kinematic/static bodies rotate. A bound scene
entity must have no parent and identity scale while attached; reject binding or
stepping after violating those restrictions. This deliberately avoids silently
approximating parent shear or treating visual scale as collider resizing. Changing
shape/size uses an explicit checked body reconfiguration at the update boundary.

An application may integrate physics bodies with objects from any scene system;
the physics target has no Scene dependency. Physics operations are public, so an
application-owned integration can read body state, set poses and step the world
without linking `Panda::Scene`. The optional `Panda::PhysicsScene` target provides
`SceneBinding` for root, identity-scale Scene entities. Its bound Scene and
PhysicsWorld must outlive the binding and must not move while it exists. The
binding stores non-owning references, so keeping both owners alive is the
application's responsibility. The application calls `SceneBinding::step` from its
update callback when it wants the adapter to sample and publish poses. Publication
stops at the first error. Static pose is fixed until explicit
reconfiguration. The adapter detects missing/deleted entities and detaches with a
diagnostic; it does not recreate them. Scene gizmos request teleports/targets through
the PhysicsWorld rather than writing an authoritative dynamic pose directly.

Dynamic teleport clears velocity by default; `TeleportVelocity::Keep` is explicit. Kinematic
target displacement and shortest-arc quaternion rotation over fixedDt determine
surface velocity at contacts. `teleport` marks a discontinuity and produces zero
kinematic velocity for that step. Reject targets with nonrepresentable orientation
or an unsupported bound entity transform. Forces accumulate for one step and then
clear; impulses affect velocity immediately. No sleeping or warm-started stable
stacks are promised.

Collision filters are uint32 layer and mask; a pair interacts only if each mask
contains the other's layer. `Contact` contains the two Body handles, world point,
normal A-to-B, penetration and normal impulse. Report current contacts after each
step in stable Body-ID pair order, with no event dispatcher or persisted contact
objects. Sphere-sphere, sphere-plane and sphere-oriented-box narrow phases use
closest-point tests. A broad AABB rejection precedes pair testing; the simple
first-version solver uses symplectic Euler, four sequential impulse iterations and
bounded positional correction. Restitution combines by maximum, friction by
geometric mean; both inputs are clamped to [0,1]. A configurable default maximum
of 1024 bodies makes quadratic worst-case work explicit; overflow is an error.

## Verification

Recurring CPU solver and SceneBinding checks are defined in
[quality](../../development/quality.md#tests-and-evidence). Record actual runs and
environment-specific results with the change or CI history.
