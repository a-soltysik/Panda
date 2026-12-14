# Step a CPU physics world

## Goal and boundary

The application advances a bounded CPU physics world and makes its simulated poses
visible to the renderer through an optional Scene adapter. The application chooses
when and how often to execute a fixed step. Panda integrates supported bodies,
solves current contacts and synchronizes bound entities. The module has no Vulkan or
CUDA dependency and does not provide general rigid-body behavior or continuous
collision detection; see the [physics contract](../design/contracts/physics.md) for supported shapes and solver limits.

## Preconditions

1. A live `PhysicsWorld` is used from the thread that created it. Integration
   operations are serialized on that thread.
2. `SceneBinding` requires live `Scene` and `PhysicsWorld` objects that outlive it
   and are not moved while the binding exists. A custom integration calls the
   public `PhysicsWorld` operations directly.

## Main flow

1. **Create bodies.** The application calls `PhysicsWorld::createBody` with explicit
   collider shapes and poses. Dynamic bodies are spheres; boxes and planes are static,
   while kinematic bodies may be spheres or boxes. Physical dimensions are in meters
   and do not come from render meshes.
2. **Choose an integration.** For Panda Scene synchronization, the application
   creates a `SceneBinding` and binds bodies to root entities with identity scale.
   Binding initializes each body pose from its entity and uses public
   `PhysicsWorld` operations. A custom scene integration can use those same
   operations without linking `Panda::Scene`; a standalone world can call
   `PhysicsWorld::step` directly.
3. **Choose fixed updates.** The application creates a `FixedStepAccumulator` with
   the world's fixed interval and an explicit per-update step limit. It passes
   elapsed seconds from a monotonic clock to `advance`, with `SceneBinding::step` as
   the callback. The helper runs up to the limit and retains any remaining time.
   For each selected tick, the adapter checks bound entity transforms, detaches
   deleted entities with a warning and samples kinematic target poses.
4. **Integrate and solve.** `SceneBinding` submits kinematic targets and calls
   `PhysicsWorld::step`. The world integrates dynamic spheres with symplectic Euler,
   rejects noninteracting pairs through filters and AABBs, then computes sphere-sphere,
   sphere-box or sphere-plane contacts. Four sequential impulse iterations apply
   restitution and bounded friction; bounded positional correction reduces overlap.
5. **Publish state.** The adapter writes dynamic and kinematic poses back through
   checked Scene setters. Static colliders stay fixed. The application can then
   create a render view from the updated Scene and read the step's contacts before
   another world mutation.

```mermaid
sequenceDiagram
    participant A as Application
    participant F as FixedStepAccumulator
    participant B as SceneBinding
    participant S as Scene
    participant W as PhysicsWorld
    participant R as Renderer
    A->>W: Step 1 - createBody(description)
    A->>B: Step 2 - create(scene)
    B->>W: Step 2 - getFixedTimeStep()
    W-->>B: Step 2 - fixed interval
    A->>B: Step 2 - bind(body, entity)
    A->>F: Step 3 - create(worldFixedStep, maximumSteps)
    A->>F: Step 3 - advance(elapsedSeconds, callback)
    F->>B: Step 3 - step() once for each due tick
    B->>S: Step 3 - validate roots and sample kinematic poses
    B->>W: Step 3 - setKinematicTarget(...)
    B->>W: Step 4 - step()
    W->>W: Step 4 - integrate, detect and solve contacts
    W-->>B: Step 4 - step result
    B->>W: Step 5 - getBodyState(body)
    W-->>B: Step 5 - current body state
    B->>S: Step 5 - publish dynamic and kinematic poses
    A->>R: Step 5 - createRenderView(updatedScene)
    A->>W: Read contacts before the next mutation
```

## Variants and errors

|                    | Point and condition                                                   | Response                                                            | Resulting state and next action                              |
|--------------------|------------------------------------------------------------------------|---------------------------------------------------------------------|--------------------------------------------------------------|
| **Error&nbsp;1**   | Step 1: a shape, pose, mass or fixed-step value is invalid              | Return `InvalidArgument` before publishing a body or advancing       | Correct the input; the existing world remains usable         |
| **Error&nbsp;2**   | Step 1: the body limit is reached                                      | Return `ResourceExhausted`                                           | No body is added; remove a body or raise the configured cap  |
| **Error&nbsp;3**   | Step 3: a bound entity gains a parent or nonidentity scale              | Reject the step before advancing the world                           | Restore a supported root transform and retry                  |
| **Error&nbsp;4**   | Step 3: an application edits a dynamic or static pose directly          | Reject the step; use `PhysicsWorld::teleport` or explicit static reconfiguration | Repair the authoritative pose and retry             |
| **Variant&nbsp;1** | Step 3: a bound Scene entity was deleted                                | Emit a warning and detach its body association                       | The body remains in the world; other bodies continue          |
| **Error&nbsp;5**   | Any world operation runs on a different thread from creation            | Return `InvalidArgument`                                             | Retry on the owning thread                                    |
| **Variant&nbsp;2** | Step 2: the application uses a custom scene system                     | Use public `PhysicsWorld` operations and map body state to its objects | No dependency on `Panda::Scene`                                   |

## Notes

**Authority.** Physics owns dynamic sphere motion. An application teleports a
dynamic body explicitly; it does not edit the bound entity's pose directly.
Kinematic entities supply target poses. Static colliders stay fixed until explicit
reconfiguration. This keeps the application GUI and simulation from overwriting one
another during a step.

**Contacts.** `PhysicsWorld::getContacts` returns a read-only span in stable body-slot
pair order. Each contact normal points from `bodyA` to `bodyB`; the span remains valid
until the next step or any world mutation. Contact data is a current snapshot, not an
event stream.

**Scope.** The first version does not simulate dynamic rotation, torques, rolling,
stable stacks or continuous collision detection. A large fixed step can let a fast
sphere cross a plane; the [physics example](../../examples/physics/README.md) shows
the fixed-step helper and collider/Scene separation. At render rates above the
physics rate, the Scene may be rendered on multiple frames without a new pose;
there is no interpolation. If work stays above the configured catch-up limit, the
helper retains the backlog and the simulation falls behind elapsed wall time.
When intentionally pausing, stop calling `advance` and restart the clock baseline
before resuming. The accumulator retains any backlog that existed before the pause.

## Related information

- [Prototype physics contract](../design/contracts/physics.md) defines supported
  shapes, solver limits, filters, pose authority and failure behavior.
- [Scene transforms](../design/contracts/scene.md#transforms-and-camera-conventions)
  explains hierarchy and transform representation.
- [CPU physics prototype](../../examples/physics/README.md) shows the runnable
  example and its catch-up policy.
