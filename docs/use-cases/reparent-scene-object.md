# Reparent a scene object while preserving its world transform

## Goal and boundary

An application changes an object's parent while keeping its current world transform. The flow starts with an object and optional new parent in a `Scene` and ends with the new hierarchy or an error. `Scene::setParent()` with `ReparentMode::KeepWorld` owns the calculation and publication; the application does not edit the object's local transform itself.

## Preconditions

1. The object and optional parent are live in the same `Scene`.

## Main flow

1. **Request the reparent.** The application calls `Scene::setParent(object, newParent, ReparentMode::KeepWorld)`.
2. **Prepare a representable local transform.** Scene checks the handles and hierarchy cycle, reads the object's current world transform and computes the local transform relative to the new parent. When the new parent is empty, the current world transform becomes the new local transform.
3. **Publish the hierarchy change.** If the resulting transform is representable as TRS, Scene attaches the object to the new parent and invalidates derived transforms for the affected subtree.

```mermaid
sequenceDiagram
    participant A as Application
    participant S as Scene
    participant D as SceneState
    A->>S: Step 1 - setParent(object, newParent, KeepWorld)
    S->>D: Step 2 - validate handles and cycle, then compute candidate local TRS
    D-->>S: Candidate transform or Error
    S->>D: Step 3 - attach object and invalidate descendant transforms
    D-->>S: Updated hierarchy
    S-->>A: Success
```

## Notes

**Representability.** A parent with nonuniform scale combined with a rotated child can require shear in the child's new local matrix. Scene stores local TRS, so it rejects a keep-world change when that result cannot be represented; it does not approximate the transform.

**Failure guarantee.** Scene computes the candidate before changing the parent link. A rejected operation leaves the existing hierarchy and world transform unchanged.

## Variants and errors

|                    | Point and condition | Response | Resulting state and next action |
|--------------------|---------------------|----------|---------------------------------|
| **Variant&nbsp;1** | Step 1: `newParent` is empty and the world transform is representable as TRS | Reparent the object as a root while preserving its world transform | The world transform becomes its local transform |
| **Error&nbsp;1** | Step 2: a handle is stale or belongs to another Scene, the new parent creates a cycle or has a singular transform, or the result requires shear | Return `InvalidArgument` without attaching the object | Choose a valid parent or use `KeepLocal` if preserving world placement is not required |

## Outcomes

**Success.** The object has the requested parent and the same world transform; descendants retain their world placement through the updated parent transform.

**Failure.** The original parent relationship and world transform remain valid.

## Related information

- [Scene entities and transforms](../design/contracts/scene.md#entities-and-transforms) defines hierarchy, local TRS and transform validation.
- [UC Prepare a render view from scene objects](render-scene-transforms.md) explains how Scene updates derived transforms when building a renderer snapshot.
- [Scene API](../design/contracts/scene.md) documents the `ReparentMode::KeepLocal` alternative.
