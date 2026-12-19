# Scene, assets, and tools contract

Contract for optional Scene, transforms, persistence, import and tools.
Applications can provide renderer input directly without `Scene`, `Tools` or ECS.
`Panda::Scene` supplies an optional CPU-side scene model over that interface;
snapshots copy scene data into renderer input. Core supplies geometry helpers, and
applications own GPU uploads.

## Entities and transforms

Entities compose data; they do not need to inherit from a base class with virtual
`update`, `render`, and `compute` methods. Application classes may hold entity and
resource handles and register callbacks.

The authoritative local transform is translation, a normalized quaternion, and
scale. Derive and cache world matrices when dependencies change. Quaternions express
rotation, not translation, nonuniform scale, or shear; matrices remain appropriate
for the derived affine transform used by rendering.

The intended conventions are right-handed coordinates, Y up, camera-local forward
along -Z, meters, seconds, and radians in APIs. GUI angles may be shown in degrees.
Projection/depth and public math conventions are specified below; the separate
shader ABI is specified in the rendering contract.

Hierarchy rules:

- An entity has at most one parent; reject cycles and cross-scene parenting.
- World transform is parent world multiplied by local transform.
- Local and world operations are explicitly named; callers do not manually update caches.
- Reparenting distinguishes keeping the local transform from keeping the world transform.
- Local storage remains TRS. A keep-world operation that cannot represent the result
  because of shear or a singular parent fails explicitly instead of approximating silently.
- Nonuniform parent scale combined with child rotation can produce a sheared world
  transform. Rendering must not pretend the resulting matrix is pure rotation and scale.

Negative scale is a reflection, not a request to render the inside of a cube. The
renderer handles winding parity and the appropriate normal transform. Use material
face selection for an inward-visible domain; see [rendering](rendering.md).
The singular-transform policy is below; do not divide by zero or silently
invent an inverse.

## Public scene boundary

Use a move-only `Scene` with stable internal storage, owned by the application.
Scene construction and snapshot preparation operate on CPU state independently of
any Engine. If a Scene or snapshot retains GPU handles, each originating Engine
must outlive those handles.
The C++ scene types live in `panda::scene`; Engine and shared
renderer resources remain in `panda`. Ordinary headers expose Panda
object handles, descriptions and value snapshots, not an application registry. Scene
storage types stay private; public `Transform` is a value, not a mutable registry
component reference. Mutators validate and mark derived data dirty themselves.

The public scene API provides these behaviors:

- Create an empty scene. Create objects with a name, identity local transform and
  no parent; attach application-created mesh handles with tint and a registered material ID,
  and optional camera/light values; prepare renderer input from the scene state. Core provides CPU geometry
  helpers for cube, plane and sphere meshes; the application caches and uploads GPU meshes.
- Check scene identity and the slot reuse count when resolving handles. Support explicit
  subtree deletion or deletion of one object; reject the latter when it has children.
- Return local transforms as value snapshots. Validate edits before committing,
  leaving the previous state unchanged on failure. World queries update required
  caches and return the complete affine matrix, including shear. World edits and
  reparenting reject singular or unrepresentable results rather than approximating.
- Allow visibility changes without stopping compute or physics or deleting children.
  The active camera must belong to the scene; rendering without one fails clearly.
- Retain optional image-based lighting and skybox handles for the scene and copy
  them into each render snapshot. The renderer validates their Engine ownership,
  upload completion and texture compatibility before submission.
- Assign every object a stable scene-lifetime ID, allow an explicit ID when creating
  an object, and support lookup with ordinary absence.
  Preparing renderer input validates scene data and the camera. Rendering validates
  resource ownership and follows the [frame protocol](resources.md#frame-and-window-state).

`Entity` is a small non-owning value with scene-instance identity and an opaque
runtime identifier that includes the slot reuse count. It has no scene pointer to dereference after
scene destruction; all resolving operations take a live Scene. Moving a Scene
preserves identity; replacing/loading a different scene does not. Result-returning
operations report `InvalidArgument` for stale or cross-scene handles; `isAlive()`
returns false. Do not expose the raw ID as a persistent identifier.

`ObjectId` is a 64-bit identifier assigned to every object, unique within one
Scene's lifetime; deleted IDs are not reused. Scene generates IDs by default, and a
caller may provide an ID when creating an object; duplicates are rejected. This
explicit-ID path supports scene reconstruction. The application chooses the ID file encoding.
Names are editable labels, may repeat, and never substitute for IDs.

Application data and callbacks remain application-owned; applications must handle
scene-object deletion explicitly. Deletion of the active camera clears the selection;
it does not secretly select another camera. GPU retention follows the
[resource lifetime rules](resources.md#frame-contexts-and-retirement).

## Application integration

Applications may use their own classes, ECS or other storage and retain scene or
renderer handles in their data. Panda does not expose a native ECS registry or
serialize application components. Any future adapter needs a concrete use case and
an explicit ownership and lifecycle contract.

## Transforms and camera conventions

Public math values use GLM's single-precision types directly: `glm::vec3`,
`glm::vec4`, `glm::quat` and `glm::mat4`. GPU blocks have separate explicit
packing; never memcpy a Transform as a shader block or serialize raw GLM storage.
The public quaternion convention is named x/y/z/w fields; construction helpers
avoid confusing GLM constructor argument order.

Do not force global GLM handedness/depth flags on a consumer. Use explicitly
right-handed, zero-to-one projection functions internally. Panda and its consumer
must use compatible GLM settings. Require both `GLM_FORCE_QUAT_DATA_WXYZ` and
`GLM_FORCE_QUAT_DATA_XYZW` to remain undefined; the external-consumer probe must
cover include order and configuration. Do not silently convert a differing binary
ABI.
[GLM configuration](https://github.com/g-truc/glm/blob/master/manual.md) and
[explicit projection functions](https://github.com/g-truc/glm/blob/master/glm/ext/matrix_clip_space.hpp).

`Transform` stores position, rotation and scale; defaults are zero, identity and one.
Local matrix is T * R * S, world is parentWorld * local, and matrices multiply column
vectors. Reject non-finite fields; normalize a finite quaternion whose norm is at
least 1e-8, otherwise fail. Scale components must have absolute value at least 1e-6;
negative components are legal reflections. Use visibility to hide objects, not zero
scale. Non-finite derived world results fail validation before frame submission.

Compute world/normal matrices only when local or ancestor state changes. World
queries update necessary ancestors even before rendering; no public `update_matrix`
call is required. Keep-world reparenting computes inverse (newParentWorld) * oldWorld
and commits only if a local TRS reconstructs it. Detect shear using normalized basis
orthogonality (tolerance 1e-5) and require reconstruction residual at most 1e-5 relative
to matrix magnitude. For inverse validation, reject zero-length basis columns,
absolute determinant of the column-normalized basis at most 1e-8, non-finite results,
or max-element residual of A * inverse (A) against identity above 1e-4. Do not test
only determinant != 0. Put a negative
determinant's sign on the X scale for deterministic decomposition; quaternion sign
equivalence must not count as a changed physical orientation. Tolerances are testable
float-policy choices, not a promise of arbitrary numerical scale range.

The normal matrix is inverse-transpose of the world linear transform, not just its
rotation quaternion. Derived shear is allowed for ordinary mesh rendering; a world
operation requiring TRS fails when it cannot represent it. Gizmos/physics/physical
domains must report unsupported shear rather than silently dropping it. Their exact
shape restrictions are specified in the tools and physics contracts below.

Use conventional depth: near maps to 0, far to 1, clear depth 1, comparison LESS_OR_EQUAL.
Perspective has a finite positive near plane and far > near; initial camera values
are vertical FOV 60 degrees (API radians), near 0.05 m and far 1000 m. Orthographic
height is positive and clipping uses the same depth convention. Aspect follows the
render extent unless explicitly fixed. Apply the Vulkan Y correction once in the
projection matrix and use a positive-height viewport. Raster winding, shadow
projection and shader helpers must agree; no second hidden Y flip is allowed.
Reversed-Z, infinite-far projection and floating-origin worlds are outside version one.
[Vulkan depth convention](https://docs.vulkan.org/guide/latest/depth.html).

A camera's world basis must have positive uniform scale and no shear; use its
translation and orthonormal rotation for the view, ignoring that uniform scale for
the lens. Reject a reflected, nonuniformly scaled or sheared active camera during
render preflight rather than producing an accidentally distorted projection.
This restriction is narrower than ordinary mesh transforms. Light direction/shape
rules are specified in the rendering contract.

## First useful scene

A `Scene` starts empty. Create an entity, attach a perspective or orthographic camera
with `Scene::setCamera()`, select or clear it with `Scene::setActiveCamera()`, and
add lights with `Scene::setLight()`. Create and upload meshes through Core, attach
them with `Scene::setMesh()`, and call `Scene::createRenderView()` to build the
renderer snapshot. After uploading environment cubemaps, applications may set
scene-wide lighting and skybox handles with `Scene::setEnvironment()` and
`Scene::setSkybox()`. These calls validate sampled RGBA16F cubemap metadata and
required mip counts; renderer submission checks Engine ownership and upload completion.

The [scene hierarchy example](../../../examples/scene_hierarchy/README.md) shows this Scene API
with independently transformed objects. The shorter [simple_scene example](../../../examples/simple_scene/README.md)
shows the direct-renderer route without Scene. The application owns the loop and any
physics or compute stepping; rendering reports a submitted completion point or an
explicit skipped-frame status.

Core geometry helpers create a centered unit cube, an XZ plane with one-meter sides
facing +Y, and a sphere of radius 0.5 m. Choose sphere tessellation when creating CPU
geometry, then reuse the geometry or uploaded mesh rather than rebuilding it each
frame. An inward-visible domain uses `RenderFace::Back`.

## GPU clouds and simulation domains

An application submits its particle visualization as a
[procedural instanced draw](rendering.md#procedural-instanced-draws). It can use
an ordinary scene node as the visualization's transform anchor. The application
owns the draw, buffers and shader layouts.

The domain and particles are distinct objects. Moving or rotating a physical domain
does not automatically parent or teleport the particles. The application solver
uses the domain's previous/current pose and extent changes to compute wall motion
and physical effects such as pressure. Panda renders the result and provides editing
and scheduling boundaries; it does not implement those equations.

Moving an entire visualization in local space is also valid, but is a separate
operation from moving physical boundaries through a simulation. Configuration and
tools must make that distinction clear. Buffer count changes or solver resets are
explicit apply/reinitialize operations at a safe update boundary.

## Tools

The optional tools module provides scene selection, transform inspection/gizmos,
camera/light/material controls, and direct application-defined parameter panels.
It should not require a reflection system or serialization of every C++ class.

Input capture prevents a UI drag from also controlling the scene camera. Tools emit
intents applied during the allowed update phase. They do not modify buffers already
in use by compute or rendering. Physics-sensitive edits follow the body's authority
rules in the [physics contract](physics.md).

## Import and asset references

Import is an optional blocking adapter for static assets. The single import and
path contract is in [Import adapter](#import-adapter); built-in primitives and
shaders do not depend on it.

## Persistence boundary

The optional `Panda::SceneFileIO` module owns the portable scene file format.
It depends on Scene and Import. An application using Scene directly can manage
its own storage and application state. A visualization anchor uses an
`ObjectId` within its `DocumentId`.

`ObjectId` is a strong 64-bit unsigned value. Scene file I/O keeps its existing
unsigned-integer representation and numeric ordering; `getValue()` reads the
underlying value.

Every scene mesh references a material registered in that scene. A mesh
defaults to the built-in Studio entry created by Core's `createStudioMaterial()`.
Create a custom material with `Scene::createMaterial`, read and update it with
`Scene::getMaterial` and `Scene::setMaterial`, and assign it with
`Scene::setEntityMaterial`. `Scene::cloneAndAssignMaterial` gives one mesh a
private copy. Pass the material ID in `MeshComponent::materialId`.
Import registers and assigns model materials when it instantiates into a scene.
Use `Scene::getSnapshot` to read the objects, components and material table for an
application-owned format. `Scene::getObjectSnapshot` copies one live object.

## Persistence, import and tools

### Scene documents and application configuration

Use `saveScene` and `loadScene` from `panda/scene/SceneFile.hpp`. The file stores
object IDs, transforms, hierarchy, visibility, cameras, lights, settings, the
active camera, shared material edits and references to imported resources.
A resource without a portable origin or a material with application shader
bindings prevents saving.

Scene document version 2 stores `environmentIntensity` and
`screenSpaceOcclusionEnabled`. Version 1 documents remain loadable and use the
default intensity (1.0) with screen-space AO enabled.

Each imported resource carries a model path and a selector. The model path in
the file is relative to its directory. Keep the model and its sidecar files
beneath that directory when moving the scene. `loadScene` imports each model
once, selects the required resources and publishes a new scene only after
successful reconstruction. Reacquire entities by their saved `ObjectId`.
An unsuccessful save preserves the previous file.

See [UC Save and load a scene document](../../use-cases/save-load-scene-document.md).

### Import adapter

`Panda::Import` provides blocking asset import and optional instantiation into a
scene. An imported asset owns mesh/material/texture handles, the source node tree and
structured warnings; instantiation validates parent/context and commits a whole tree
or leaves Scene unchanged. Asset paths resolve beneath an explicit asset root;
absolute paths and traversal outside it are rejected. Relative texture paths use
the model file's directory, still bounded by that root. Cache images by canonical
path plus color/data usage and sampler policy. CPU mesh retention defaults off;
`retainCpuMesh=true` is explicit and reports its memory cost.

The importer exposes a selector for each returned resource and its source file. A GLB with multiple meshes needs distinct mesh selectors; texture selectors distinguish usage and sampler differences. One model import produces the handles addressed by its selectors. The JSON reader rebuilds the saved hierarchy. When inserting a model for the first time, instantiate its source tree.

Import enables the formats provided by Assimp's default import configuration.
Panda converts supported static content from those formats. The checked static-content subset covers glTF/GLB 2.0 with nodes, transforms, indexed
triangle meshes, UV0, vertex colors and core metallic/roughness material;
OBJ+MTL with basic diffuse/color/normal conversion; FBX static meshes/materials;
STL/PLY static geometry with available color. Triangulate polygons and generate
missing normals. Source tangents are optional: generate tangents from usable UV0
when normal mapping is requested; if UVs or tangent generation are unusable, warn
and disable that normal map without rejecting the mesh. glTF alpha, double-sided
and texture sampler modes map to Panda
material state; packed metallic B/roughness G/occlusion R follow the renderer
contract. Unsupported animations, skins, morphs, cameras, importer-specific lights,
extra UV sets, exotic material extensions and embedded behavior produce structured
warnings. `strict=true` turns lossy/unsupported warnings into an import error.
Do not advertise an entire Assimp extension list as tested support.

`ImportedAsset::getMeshes()`, `getTextures()`, `getMaterials()` and `getWarnings()`
return read-only spans. `findMesh()`, `findTexture()` and `findMaterial()` return
borrowed pointers. Keep each span or pointer only while its `ImportedAsset` remains
alive and is not replaced.

### ImGui and prototype utilities

Dear ImGui is an opt-in Core feature selected with
`EngineOptions::enableImGui`. The Engine owns one context and renderer overlay;
`WindowRenderer::beginFrame()` and `OffscreenRenderer::beginFrame(target)` start the
same ImGui frame surface, and the returned `RenderFrame::render(view)` finalizes it
before rendering. Destroying an unfinished frame discards its draw data. Window
input is supplied through `WindowSurface` platform hooks, so Core has no GLFW
dependency. A headless Engine can render the same UI to an offscreen target; it has
no platform input unless its application supplies one.

`Panda::Tools` provides small camera-navigation and spatial-debug-drawing utilities.
They do not depend on `Scene` or own an application loop. Camera navigation reads
the active ImGui input state, respects `WantCaptureKeyboard`, `WantTextInput` and
`WantCaptureMouse`, and returns a new pose for the application to apply. Debug
commands cover world-space lines, arrows, points, wire spheres and labels. Line,
arrow and wire-sphere commands share a `LineStyle`; points use `PointStyle`, and
labels use `LabelStyle`. Each style carries an RGBA color and a `bool depthTest`,
enabled by default. Line thickness, point size and sphere radius must be finite and
positive. Primitive calls queue commands without returning per-command errors.
`Draw::appendTo(const Engine&, RenderView&)` validates the camera and all queued commands
together, then publishes transient draws only after their shared upload batch is
accepted. Invalid data or upload errors leave the existing mesh draws intact; callers inspect
the single result from `appendTo()` and can clear or rebuild the queued commands.
These draws do not become Scene entities and do not cast shadows.

Scene editors belong to applications. An ImGui panel collects explicit edits while
the frame is active; the application validates and applies them in its update phase
before preparing the render view. The UI does not mutate Scene or replace GPU
resources from inside a draw callback. Shared material edits affect all users until
the application explicitly clones a material. Physics-sensitive edits follow the
body authority rules in the [physics contract](physics.md). No reflection system,
general editor framework or automatic serialization is implied.

## Verification

Recurring scene, import and persistence checks are defined in
[quality](../../development/quality.md#tests-and-evidence). Record actual runs and
environment-specific results with the change or CI history.

References: [glTF 2.0 specification](https://registry.khronos.org/glTF/specs/2.0/glTF-2.0.html),
[Assimp](https://github.com/assimp/assimp).
