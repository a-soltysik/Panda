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
2. `SceneBinding` requires live `Scene` and `PhysicsWorld` objects that outlive it.
   Neither owner moves while the binding exists. The binding stores non-owning
   references. A custom integration calls the public `PhysicsWorld` operations
   directly.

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
3. **Run due ticks.** The application passes elapsed time as a chrono duration and a callback to
   `PhysicsWorld::update`. The world calls it once per due tick within the work
   limit. Its callback receives no time argument. It updates application inputs and
   calls `PhysicsWorld::step` directly or calls `SceneBinding::step` to validate
   entities, submit kinematic targets and publish poses. Applications that need
   the fixed interval can query `getFixedTimeStep`.
4. **Integrate and solve.** The selected step operation integrates dynamic spheres with symplectic Euler,
   rejects noninteracting pairs through filters and AABBs, then computes sphere-sphere,
   sphere-box or sphere-plane contacts. Four sequential impulse iterations apply
   restitution and bounded friction; bounded positional correction reduces overlap.
5. **Finish the update.** The world consumes an interval after the callback commits
   one step. If Scene publication then fails, the world still consumes that interval
   and returns the error. The application can read contacts and prepare a render view
   after a successful update.

```mermaid
sequenceDiagram
    participant A as Application
    participant W as PhysicsWorld
    participant B as SceneBinding
    participant S as Scene
    A->>W: Step 1 - createBody(description)
    A->>B: Step 2 - create(world, scene)
    B->>W: Step 2 - validate world thread
    A->>B: Step 2 - bind(body, entity)
    A->>W: Step 3 - update(elapsed, prepareStep)
    loop Each due tick within the limit
        W->>A: Step 3 - prepareStep()
        A->>B: Step 3 - step()
        B->>S: Step 3 - sample root poses
        B->>W: Step 3 - setKinematicTarget(...)
        B->>W: Step 4 - step()
        W->>W: Step 4 - integrate, solve contacts and commit
        B->>W: Step 5 - getBodyState(body)
        B->>S: Step 5 - setWorldTransform(entity, transform)
        B-->>A: Step 5 - binding step result
        W->>W: Step 5 - subtract committed interval
    end
    W-->>A: Step 5 - update result
    A->>W: Step 5 - getContacts()
    A->>S: Step 5 - createRenderView(aspectRatio)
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
| **Error&nbsp;6** | Step 3: callback returns an error or throws before commit | Propagate the error or return `BackendFailure` for an exception | The tick remains pending. Repair inputs before retrying. |
| **Error&nbsp;7** | Step 3: callback returns an error after `PhysicsWorld::step` commits, including a Scene setter failure | Return the error | The committed tick is consumed. Repair partial publication without replaying it. |
| **Variant&nbsp;3** | Step 3: the application schedules ticks itself | Call `PhysicsWorld::step()` directly | Pending time is unchanged. A Scene adapter may call that operation and publish afterward. |

## Notes

**Authority.** Physics owns dynamic sphere motion. An application teleports a
dynamic body explicitly; it does not edit the bound entity's pose directly.
Kinematic entities supply target poses. Static colliders stay fixed until explicit
reconfiguration. This keeps the application GUI and simulation from overwriting one
another during a step.

**Contacts.** `PhysicsWorld::getContacts` returns a read-only span in stable body-slot
pair order. Each contact normal points from `bodyA` to `bodyB`; the span remains valid
until the next non-const world call or destruction. Contact data is a current snapshot, not an
event stream.

**Scope.** The first version does not simulate dynamic rotation, torques, rolling,
stable stacks or continuous collision detection. A large fixed step can let a fast
sphere cross a plane; the [physics example](../../examples/physics/README.md) shows
automatic stepping. Frames without a tick reuse the latest pose without interpolation.
The world retains excess time when the catch-up limit is reached. Restart the clock
baseline after a pause and call `resetPendingTime()` to discard any unwanted backlog.

## Related information

- [Prototype physics contract](../design/contracts/physics.md) defines supported
  shapes, solver limits, filters, pose authority and failure behavior.
- [Scene transforms](../design/contracts/scene.md#transforms-and-camera-conventions)
  explains hierarchy and transform representation.
- [CPU physics prototype](../../examples/physics/README.md) shows the runnable
  example and its catch-up policy.
