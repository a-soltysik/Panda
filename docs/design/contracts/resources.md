# Resource and frame contract

Accepted specification for ownership, allocation, frames and failure handling.
Implementation and device evidence follow [the plan](../../development/PLAN.md).

## Ownership

- `Engine` is the concrete, move-only API entry point and shutdown owner. It
  creates headless or window-enabled state through static functions; a window
  renderer and performance manager exist only when their features are available.
  Engine outlives scenes, resource handles, upload batches, and optional modules
  using it.
- `Engine` owns only a `unique_ptr<Impl>`. `Engine::Impl` directly owns its service
  implementations and a heap-stable
  `DeviceContext` containing only Vulkan loader, instance/surface, device handles
  and diagnostics. Services borrow their concrete dependencies; the temporary
  `EngineCreateInfo` is used only during creation.
- Moving Engine preserves its heap-owned state, service addresses, resource
  handles and issued completion points. Borrowed service references remain usable
  while the moved-to Engine lives; they do not outlive that owner.
- A scene owns its entities and components. An entity reference contains scene
  identity and a generation-aware identifier; copying it does not keep an entity alive.
- Meshes, textures, and materials use shareable owning value handles. Standard
  reference counting is acceptable; a bespoke smart-pointer framework is not a goal.
- Frame preparation/submission retains the resources it needs until their final GPU
  use completes. Removing an entity changes future frames, not already submitted work.
- Do not expose long-lived raw pointers into relocatable component storage.

The normal application owner establishes a clear RAII shutdown order. Callers release
their Panda handles before Engine destruction; they do not manually destroy Vulkan
objects in dependency order. Engine destruction drains submitted work and may wait
for it; per-object destruction must not turn into a global device idle.

## Lifetime is not synchronization

A shared handle prevents premature destruction. It does not make concurrent writes
safe. Renderer-owned camera, transform, light, and material parameter data must use
frame-safe storage or an equivalent proven update policy.

An external-memory handle grants another API access to the same allocation; it does
not order GPU reads and writes. The external-buffer API provides an explicit
CUDA/Vulkan timeline handoff, but importing a buffer alone does not make it ready for
cross-API computation. The [compute contract](compute.md) defines the handoff and
resource requirements. CPU updates and uploads also require an explicit
staging/visibility policy; mapping memory does not permit overwriting data still in use.

## Frame contexts and retirement

The initial design has two frame contexts. Before reusing one, wait only for the
completion that protects that context's command and transient resources. Frame
context count is not assumed to equal swapchain image count.

Resource destruction may enqueue deferred retirement. Reclaim an allocation only
after all relevant GPU uses are complete, including external work whose output is
not displayed. Track actual use, not only the last presentation.

Avoid routine `vkDeviceWaitIdle`, `vkQueueWaitIdle`, or CUDA stream/device-wide CPU
waits in rendering and interop. Administrative operations may block when documented.
The completion model is specified below and in the compute contract.

## Mutation and replacement

The first version supports main-thread scene mutation during the documented update
phase. It does not promise thread-safe mutation of arbitrary scene data or a parallel
ECS scheduler.

Resize/reallocation is transactional at the application-visible boundary:

1. Validate the request and prepare replacement resources.
2. Initialize them and establish any external mappings required for use.
3. Publish the replacement at a safe point.
4. Retire old resources after their last use.

Failure before publication keeps the previous valid state. This is not a promise
that GPU work already submitted can be rolled back. Swapchain recreation has a
separate failure rule below; it cannot promise that an obsolete surface remains usable.

Shared material changes affect all users. Applications clone a material explicitly
when private parameters are needed; per-instance tint is not a material clone.

## Errors

Use `std::expected<T, Error>` for recoverable operation failure. Use `std::optional`
when absence is an ordinary result, not to hide a diagnostic. Fallible construction
uses factories; recoverable result types are `[[nodiscard]]` where appropriate.

Use one `Error` and `Result<T>` model across Panda components. `ErrorCode` groups
failures by a useful caller response rather than by native operation: correct an
`InvalidArgument`, change a request or environment for `Unsupported`, release
resources before retrying `ResourceExhausted`, adjust or retry a `Timeout`, recreate
a lost `Surface`, or stop using/rebuild a lost `Device`. `BackendFailure` means the
engine has no general recovery action; inspect its message and diagnostics.
`Error` owns its message, carries an optional `{api, code}` native status, and stores
the `std::source_location` where it was formed. It does not need a separate operation
string or per-operation enum. Callers that only need simple handling can check
`if (!result)` and display `result.error().message`; callers that can recover can
inspect `Error::code`, and detailed logs can include `native` and `source`.
The Vulkan adapter explicitly classifies statuses with known recovery actions;
unknown native status defaults to `BackendFailure` while preserving its raw code.
The Vulkan result switch is exhaustive under `-Wswitch-enum`, so adding a distinct
SDK result requires a deliberate recovery-category decision.

Do not throw exceptions for Panda error propagation. Catch exceptions from
dependencies at a meaningful adapter boundary and convert them once into the public
error model.

Do not wrap every `std::vector::push_back` or allocation in a catch block. Catastrophic
allocation failure and broken fundamental invariants may terminate with a useful
diagnostic. An explicit checked fatal/expect operation is allowed and must remain
active in release builds; unchecked access to an empty result is not that operation.

Text diagnostics display a best-effort short function name: the last two qualified
components, without ordinary template arguments or parameters. Lambdas display as
`<lambda>` and operators retain their operator spelling. Shortening uses a fixed
128-byte stack buffer without extra allocation; unusually complex signatures can
be approximate or truncated. File and line still identify the call site, and
the original `std::source_location` remains available to logger sinks. Text sinks
and fatal diagnostics display paths inside Panda relative to its source root,
using a non-owning view without filesystem queries or allocation. Paths outside
that root retain their original spelling.

Fatal diagnostics first write and flush their allocation-free context directly to
stderr, independently of logger filters, sinks and locks. With
`PANDA_ENABLE_STACKTRACE=ON` (the default), they then attempt a `std::stacktrace`
limited to 32 frames before aborting, retaining diagnostic helper frames rather than
skipping a fixed prefix. Trace capture/symbolization may allocate;
failure or an empty trace does not prevent abort. Optimized builds may omit frames,
and source/function detail depends on available debug symbols.

Ordinary logging does not capture stacks. Call `log::writeWithStacktrace` explicitly
with a severity, checked format text and arguments (optionally an explicit Logger).
Collection occurs only after filtering. Failure preserves the original message;
other normal logging/formatting allocation failures can still propagate. The trace
belongs to the current thread at the logging call; C++23 does not recover an
exception's original throw stack. Disabling stack traces keeps these APIs usable
and emits the ordinary message without a trace.

Log sink write and flush operations are nonthrowing and return
`std::expected<void, log::SinkError>`. Stream adapters contain formatting and stream
exceptions at this boundary. The logger reports sink failure directly to stderr
and continues delivery to other sinks. Message formatting before delivery retains
the ordinary allocation-failure policy.

Do not apply a blanket no-exceptions compiler flag if it prevents the dependency
adapters from catching exceptions. Keep Vulkan-Hpp's nonthrowing configuration
consistent across translation units; exact macros depend on the pinned version.

Asynchronous GPU errors can be discovered after a successful enqueue. No general
device-loss recovery or rollback system is required in the first version. Failure
must still avoid an infinite wait on work that was never submitted or signaled.

## Handles and API boundary

The table describes public API behavior. Implemented declarations are documented in
their public headers; entries without public declarations remain planned contracts.

| Type/operation | Semantics |
|---|---|
| `Engine::create(EngineOptions) -> Result<Engine>` | Creates a headless Engine with stable, heap-owned state; operations are serialized. |
| `Engine::createWithSurface(WindowSurface&, EngineOptions) -> Result<Engine>` | Creates a window-enabled Engine; the borrowed surface and native window outlive it. |
| `Engine::getDeviceInfo() -> DeviceInfo` | Copies device identity and driver diagnostics. Queue-family indices and optional-feature flags are not part of DeviceInfo. |
| `Engine::getFeatures() -> EngineFeatures` | Copies the effective window, validation, performance and external-export feature state. |
| `Engine::getResourceManager() -> const ResourceManager&` | Borrows creation operations for buffers, textures, meshes and offscreen targets. |
| `Engine::getSubmissionManager() -> const SubmissionManager&` | Borrows upload-batch creation and completion observation operations. |
| `Engine::getOffscreenRenderer() -> const OffscreenRenderer&` | Borrows the renderer for explicit target-based rendering and pixel readback. |
| `Engine::getWindowRenderer() -> const WindowRenderer&` | Borrows the window renderer; `expect` fails if Engine has no window surface. |
| `Engine::getPerformanceManager() -> PerformanceManager&` | Borrows frame timing queries and samples; `expect` fails when sampling is not active. |
| `Engine::getExternalBufferManager() -> ExternalBufferManager&` | Borrows external-buffer creation and GPU ownership handoffs; unsupported operations return `Unsupported`. |
| `Buffer`, `Texture`, `Mesh`, `OffscreenTarget`                                                     | Copyable typed handles around shared resource state; empty handles are detectable and rejected where a resource is required                                       |
| `ResourceManager::createBuffer(BufferDesc) -> Result<Buffer>`                                      | Fixed byte size and creation usage; never implicitly resize an existing Buffer                                                                                    |
| `ExternalBufferManager::createBuffer(BufferDesc) -> Result<ExternalBuffer>`                        | Creates a device-local dedicated allocation and exports its memory handle plus an optional paired timeline-semaphore handle                                       |
| `ExternalBufferManager::releaseToExternal(const Buffer&) -> Result<ExternalTimelineValue>`         | Submits a Vulkan ownership release and signals the paired timeline semaphore                                                                                      |
| `ExternalBufferManager::acquireFromExternal(const Buffer&, ExternalTimelineValue) -> Result<void>` | Waits on the external timeline value and queues the Vulkan ownership acquire                                                                                      |
| `ExternalBuffer`                                                                                   | Owns the Vulkan buffer, allocation handle and optional paired timeline-semaphore handle; handles alone do not synchronize access                                  |
| `CudaSession::importBuffer(ExternalBuffer) -> Result<SharedCudaBuffer>`                            | `Panda::Cuda` imports and maps a matching-device allocation once and imports its optional paired semaphore; it does not submit compute or synchronize with Vulkan |
| `CudaSession::close() -> Result<void>`                                                             | Releases the session only after all `SharedCudaBuffer` owners are gone                                                                                            |
| `ResourceManager::createTexture(TextureDesc) -> Result<Texture>`                                   | Optimal-tiled 2D image with one mip and layer, sample count one, and undefined initial contents                                                                   |
| `ResourceManager::createOffscreenTarget(OffscreenTargetDesc) -> Result<OffscreenTarget>`           | Single-sample RGBA8 sRGB color target for offscreen rendering and explicit readback                                                                               |
| `ResourceManager::createMesh(MeshDesc) -> Result<Mesh>`                                            | Fixed vertex storage and optional 16- or 32-bit index storage; does not submit work                                                                               |
| `UploadBatch::write(Buffer, offset, span<const byte>) -> Result<void>`                             | Copies the caller's bytes into owned staging before returning; validates destination bounds and transfer usage                                                    |
| `UploadBatch::write(Mesh, vertexBytes, indexBytes) -> Result<void>`                                | Snapshots the complete mesh payload; a failed call queues none of that mesh's buffers                                                                             |
| `UploadBatch::write(Texture, span<const byte>, rowPitchBytes) -> Result<void>`                     | Copies a full texture using tightly packed rows when pitch is zero                                                                                                |
| `UploadBatch::write(Texture, span<const byte>, TextureUploadRegion) -> Result<void>`               | Copies one validated region; multiple regions for one texture must use the same batch                                                                             |
| `UploadBatch::submit() -> Result<CompletionPoint>`                                                 | Submits on the same graphics/compute queue; no CPU wait for completion                                                                                            |
| `SubmissionManager::poll(CompletionPoint) -> Result<bool>`                                         | Reports GPU completion or failure; not a presentation/display timestamp                                                                                           |
| `SubmissionManager::wait(CompletionPoint, timeout) -> Result<WaitStatus>`                          | Explicit administrative wait; timeout is distinct from completion and backend failure                                                                             |

Materials are planned context-bound resources with shared ownership. Empty material
handles must be detectable and rejected where a material is required; their public
creation and access API will be designed during implementation. See the
[material contract](rendering.md#programs-materials-and-application-resources).

`EngineFeatures::externalBufferExportEnabled` is `true` only when Engine enabled
external-memory export. It does not guarantee every requested usage can be
exported; `ExternalBufferManager::createBuffer` checks the actual usage.
`externalSemaphoreExportEnabled` separately reports opaque timeline-semaphore
export. A buffer created without that capability has no semaphore handle, and
handoff requests return `Unsupported`. `DeviceInfo` contains no queue-family
indices: Panda does not expose the native device or queue needed to act on them.

`EngineOptions::enableValidation` enables the installed Khronos validation layer and
registers a `VK_EXT_debug_utils` callback that routes diagnostics to the Panda logger.
It does not depend on Vulkan-layer environment variables. Requesting validation when
the layer or debug-utils extension is unavailable returns an `Unsupported` error.

`Result<T>` means `std::expected<T, Error>`, not another result framework.
`CompletionPoint` is an opaque Engine identity plus a committed value from its
`SubmissionQueue`. That queue owns one Vulkan timeline semaphore whose increasing
integer counter orders all submissions sent through it, including upload, frame
and presentation-recovery work. Each accepted submission signals the next value;
when the counter reaches N, queue work through that signal is complete. The counter
covers queue work only. Window-enabled Engine use of swapchain images is tracked
separately by per-image present fences. A default token means no submitted work;
empty and foreign tokens are rejected by poll/wait. Moving Engine preserves its
issued tokens and the addresses of its borrowed service objects. A moved-from
Engine is valid only for destruction, another move and `isValid()`; service getters
fail through the checked contract. `getWindowRenderer()` also fails when no window
renderer was created, and `getPerformanceManager()` fails when sampling is inactive.
Service references must not outlive the moved-to Engine.
No public API lets a caller signal it, fabricate future values, or use it after
Engine destruction. `Error` has an action category, owned message, optional native
backend status and source location; it does not retain references to temporary strings.

Keep `BufferDesc` small: byte size, usage flags and memory intent. The ordinary
native extension uses Vulkan-Hpp usage flags rather than inventing a complete mirror
of Vulkan. Meshes and
textures provide higher-level factories. No public general-purpose memory mapper
is needed initially: uploads handle CPU writes; a test/readback helper can explicitly
wait, invalidate and copy results. Exported buffers use a separate factory, not an
option that changes ordinary buffer behavior.

The implemented `BufferDesc` provides byte size, `BufferUsage` and `BufferMemory`
intent. `BufferUsage` supports `TransferSource` for readback/copy operations,
`TransferDestination` for uploads and `Storage` for external compute access; these
may be combined. `None` and unknown bits are rejected. `ResourceManager::createBuffer` creates ordinary, non-exportable buffers
with undefined initial bytes. `ExternalBufferManager::createBuffer` is a separate
operation that requires external-memory support and always uses device-local memory.
`Device` requires
device-local memory; `Upload` requires host visibility and prefers coherence;
`Readback` requires host visibility and prefers caching. These intents grant no
CPU mapping or GPU access permission.

`ResourceManager::createBuffer` creates the native buffer, queries its ordinary and
dedicated requirements, allocates from the Engine's pool and binds at that range's
offset. Failure publishes no handle. A last `Buffer` release destroys the native
buffer before returning its range. The pool and device remain stable when Engine
moves; destroying Engine with live Buffer, Texture or Mesh owners is a checked fatal violation.
Upload submissions retain their staging, destination buffers and command pools
until confirmed completion. Engine drains these internal owners before checking
for remaining external resource owners. Unsubmitted upload batches still borrow
Engine and must be destroyed before it.

`TextureDesc::extent` is a `glm::uvec2` in texels (`x` width, `y` height), its
format is `PixelFormat`, and its usage is `TextureUsage`. `PixelFormat` currently
supports `Rgba8Unorm`, `Rgba8Srgb`, `Bgra8Unorm` and `Bgra8Srgb`, the formats used
by Panda's public upload and material paths. `TextureUsage` supports
`TransferDestination` and `Sampled`; texture uploads require both. `None` and
unknown formats or usage bits are rejected. Formats such as BC1 and depth/stencil,
and uses such as input attachments, are not part of the public texture catalog.
Renderer-owned attachments keep their native Vulkan formats and usages private.
`OffscreenTargetDesc::extent` and
`ImageReadback::extent` use the same x/y order in pixels. `Texture::getExtent()`
and `OffscreenTarget::getExtent()` return zero components for empty handles.
`TextureUploadRegion` uses a signed `glm::ivec2` texel offset and an unsigned
`glm::uvec2` texel extent; negative offsets are rejected before native copy
recording. Texture creation fixes optimal tiling, one mip, one array layer and
one sample, with undefined initial
contents. Because each texture owns a default image view, usage must include at least
one supported view-capable bit. `ResourceManager::createTexture` checks optimal-tiling
format/usage support and the requested extent against the physical device before
creating the image. It then queries ordinary and dedicated requirements, requests
device-local memory from the image partition of the Engine pool and binds the image
at that range's offset. Failure publishes no handle.
A successful creation also gives the texture one internal default 2D image view
spanning its sole mip and layer. The public catalog contains color formats, so the
view selects color. The Texture retains the view and destroys it before the image.
A last `Texture` release destroys the image before returning its range. Upload
requires both transfer-destination and sampled usage. It accepts the four public
RGBA/BGRA formats and snapshots source bytes into owned staging. Source row pitch
is a byte stride between rows; zero means tightly packed. A texture can be
published by one batch only, while that batch may write multiple regions. After submit,
the image transitions from undefined to transfer destination and then shader-read
layout. Texels not covered by the supplied regions remain undefined. Published sampled
textures are immutable; edits publish a replacement handle.

`MeshDesc` gives a nonzero vertex count and byte stride, plus an optional nonzero
index count and `MeshIndexType` (`UInt16` or `UInt32`). `ResourceManager::createMesh` derives
the byte sizes, creates device-local vertex and optional index buffers with transfer
destination usage, and publishes one copyable `Mesh` only after all buffers are
ready. If index-buffer creation fails, the unpublished vertex buffer is released.
`Mesh` exposes counts, stride and byte sizes, but not its component buffers or native
Vulkan handles. `UploadBatch::write` requires exactly the described number of vertex
and index bytes; pass an empty index span for a non-indexed mesh. The call snapshots
both buffers into owned staging as one logical write. If either staging allocation
fails, no part of that mesh write is queued and earlier batch writes remain intact.
The API does not define vertex attributes or inspect index values; pipeline layout
and draw validation belong to rendering.

The Vulkan device and native resource handles remain private to the backend.
Descriptor and pipeline interfaces belong to the later frame-rendering task.
Selected-device diagnostics are available through `Engine::getDeviceInfo()` without
exposing a device object.

Engine identity is checked when combining handles. External-buffer handoff checks
origin through the owning memory pool, so equal device UUIDs do not make
buffers from separate Engines interchangeable. Handles do not extend Engine
lifetime; external owners must be released before Engine destruction. Its destructor
drains internal in-flight retention before checking that requirement. Violating the
ownership order or encountering unsafe teardown is fatal with diagnostics rather than
use-after-free or an unbounded silent wait.

Use standard `shared_ptr` for resource state, not a public smart-pointer hierarchy.
Capture strong handles and callback state in each submitted work packet. The last
CPU release schedules native destruction on the current context execution thread, never calls
device idle. Reclamation requires both no owners and completion of all submitted
uses. Reference counting does not authorize concurrent resource mutation; version one
requires creation, mutation, native access, and final release on the serialized
context execution thread. A quiescent context may move to another thread; windowed
operations still follow the window provider's thread requirements (GLFW uses the
main thread).

## Allocation, uploads, and descriptors

Use an internal allocator with an address-ordered free list, aligned first-fit
placement, and adjacent-free-range coalescing. No relocation, aliasing, sparse
resources, defragmenter, residency manager, or allocator plugin API in version one.

- Separate pools by Vulkan memory type and by buffers versus optimal-tiled images.
  Do not support linear-tiled images initially; this avoids mixed-resource granularity
  bookkeeping without ignoring Vulkan alignment requirements.
- Lazily allocate 8 MiB host-visible blocks (including host-visible device-local
  types) and 64 MiB other ordinary blocks, capped against the selected heap size
  and maximum single-allocation size. Requests larger than half a block use a dedicated
  allocation. Honor required or preferred dedicated allocations reported by Vulkan.
  If a new pool block cannot be allocated, try one exact-size dedicated allocation;
  then return the allocation error. Failed mapping of a large host-visible block
  permits the same single smaller attempt; device loss stops immediately.
  No live-resource eviction or repeated allocation guessing.
- Keep allocation count and committed/live/pending-retirement bytes visible in
  diagnostics. Check reported limits and integer/alignment overflow. Retain at most
  one empty ordinary block per pool; release other empty blocks after retirement.
  Empty cached blocks may also be released to satisfy allocation-count or heap
  budgets. Counters report committed blocks and reserved live/retiring ranges,
  including alignment padding, rather than only application payload sizes.
  The submission layer retains resource owners until their use completes;
  releasing the retained owners triggers ordinary resource/allocator RAII cleanup.
  Pending-retirement accounting belongs to that layer, not an allocation-owner
  state that ordinary callers must manage.
- Persistently map host-visible blocks. Prefer coherent memory, but support explicit
  flush/invalidate. Separate independently reusable slices on non-coherent atom
  boundaries and keep rounded operations inside the mapped allocation.
- Keep transient parameter data associated with the frame slot that uses it, and
  reuse it only after that slot's final completion point. Choose the smallest
  ownership-safe representation for the first renderer; do not mandate a general
  linear arena or growth policy before representative frame workloads exist. Measure
  allocation count, CPU cost and high-water bytes before adding one. Explicit upload
  batches retain their staging pages through completion; adding a page must preserve
  in-flight data rather than wrap around it.
- Exportable buffers use dedicated allocations and are never suballocated from an
  ordinary shared block; the [compute contract](compute.md#current-external-buffer-behavior)
  owns the interop rules.

Every successfully created Engine initializes one graphics/compute `SubmissionQueue`
and constructs an empty `UploadManager` before their consumers. Timeline-semaphore
creation failure therefore fails Engine creation and preserves the native error.
The empty manager allocates no staging memory or offscreen execution resources;
those resources are created only when upload or rendering work is requested.
Buffer uploads use the same submission clock as presentation, including when Engine
has no window. `SubmissionManager::createUploadBatch` creates a batch from the
already initialized manager and queue. `write` snapshots nonempty caller bytes
into a persistently mapped, pooled staging page owned by the batch, validates
Engine, transfer-destination usage and destination bounds, then flushes
noncoherent memory. Writes share the current page when its remaining capacity and
alignment permit; otherwise the batch adds a page large enough for the write.
Buffer copies do not impose an artificial four-byte restriction. Texture source
offsets are conservatively aligned to four bytes and the format's texel-block byte
size.

A batch records writes in insertion order. Conservative memory barriers order each
copy after earlier queue consumers/copies and make transfers visible to later GPU
consumers and host readback. Queue order alone is not a memory barrier. `submit`
prepares command resources and the retention-list node before calling Vulkan;
success consumes the public batch and issues a CompletionPoint. Failure publishes
no point and leaves earlier writes and their staging pages available for retry,
except a lost device stops new work. Caller data may be released after `write`,
staging only after completion.

Engine reclaims confirmed packets during poll/wait, frame attempts, buffer
creation and later upload activity; shutdown drains their last committed point.
Timeout or a failed counter query keeps retention intact. Reclamation destroys
command pools before dropping buffer owners. Internal upload statistics report
pending batches and reserved pending/peak staging bytes. Staging pages are shared
within one explicit batch and retained through its completion. Cancellation or
confirmed completion releases the batch's pages through ordinary RAII and the memory
pool; pages are not cached for reuse by later batches. Cross-batch page caches and
general frame-local arenas are deferred until representative workloads can be
measured. The first renderer must associate any transient parameter data with a safe
frame slot. Explicit batch writes may allocate metadata and additional native buffers
when another page is needed.

Renderer parameter edits update CPU state, then copy a snapshot into the next safe
frame slot. A host-visible allocation is not permission to modify an in-flight slot.

Renderer-owned depth, MSAA, offscreen color and shadow attachments belong to frame
slots and are reused only after slot completion. Swapchain images belong to their
swapchain generation. Track layout and source stage/access per image mip/layer range,
including upload, mip generation, attachment writes, sampling and presentation.
Only new/discarded contents may transition from UNDEFINED; ownership/lifetime is
not a substitute for image barriers. No general transient-image aliasing graph is
needed. The [rendering specification](rendering.md) defines formats and attachment use.

Start with descriptor pools owned by frame slots, without update-after-bind or
bindless descriptors. Cache identical binding sets within a frame; reset/repopulate
after slot completion, growing pools by chunks when capacity is insufficient.
Descriptors do not own their buffers/images: the frame packet separately retains
them. Material edits and shader replacement never rewrite an in-flight set.
Persistent descriptors used inside an application callback belong to its retained
state; their mutation and last-use rules remain the application's responsibility.
Measure descriptor CPU cost before introducing persistent engine descriptor caches.

Normative constraints: [Vulkan memory allocation](https://docs.vulkan.org/spec/latest/chapters/memory.html),
[memory requirements](https://docs.vulkan.org/refpages/latest/refpages/source/VkMemoryRequirements.html),
[dedicated requirements](https://docs.vulkan.org/refpages/latest/refpages/source/VkMemoryDedicatedRequirements.html),
[descriptor pools](https://docs.vulkan.org/refpages/latest/refpages/source/VkDescriptorPoolCreateInfo.html).
The pool algorithm and sizes above are Panda design choices, not Vulkan prescriptions.

## Frame and window state

Two frame slots each own command pools/buffers, descriptor pools, transient
parameter storage, optional timestamp query pools, and retained work packets.
Frame-local data is reusable only after the slot's final `CompletionPoint`, defined
by the Engine submission queue. The first renderer chooses a minimal
safe representation; a general arena is added only if representative measurements
justify it. Explicit upload staging remains owned by its batch and submission until
completion. Cross-API work uses its external timeline semaphore and CUDA stream;
it is not represented by Engine `CompletionPoint`s. The
[compute handoff task](../../development/tasks/gpu-handoff.md) defines that ordering.

When a mesh frame changes the output configuration, wait for both slots of its
executor before replacing shared attachment and pipeline state. Prepare every
replacement attachment before publication. An allocation error leaves the
previous configuration available for a subsequent compatible frame.

When GPU timestamp sampling is enabled, the Engine-owned public
`PerformanceManager` collects a slot's ready timestamps before that slot's query
pool is reset and makes the results available without an additional GPU wait. The
[benchmarking contract](../../development/benchmarking.md#public-performance-collection)
defines the public sample shape and initial measurement boundary.

An explicit `OffscreenTarget` is retained by the execution slot until the render
completes. `OffscreenRenderer::beginFrame(target)` creates a `RenderFrame`; its
`render(view)` returns `FrameResult::Status::Rendered` without presentation.
`readPixels()` accepts only a completion point covering that
target's latest render, submits an image-to-buffer copy and waits for the copy before
returning host pixels. `WindowRenderer::renderWithCapture()` renders the scene once
into HDR, then writes format-correct SDR results to the target and acquired
swapchain image before presentation.

When `EngineOptions::enableImGui` is selected, either renderer's `beginFrame()` also
starts the Engine-owned ImGui frame. `RenderFrame::render(view)` finalizes its draw
data before scene submission. Destroying the frame without rendering discards the
pending UI frame and draw data.

For a normal frame: reclaim completed work, wait/poll the selected slot, acquire an
image, prepare and submit rendering, then present. Do not submit frame work after an
unsuccessful acquire. CPU scene updates may continue while suspended; the application
owns simulation time and must not accumulate hidden catch-up steps in Panda.
Independent compute submission without a renderable window is not part of the
current API.

Windowed rendering requires the following additional feature:
`VK_KHR_swapchain_maintenance1`, or its equivalent EXT variant, including matching
surface-extension dependencies and the enabled feature bit. Prefer KHR when available.
Vulkan 1.3 alone does not guarantee this capability. Unsupported window/device
combinations fail clearly.
Do not silently implement an older-driver fallback with unproved teardown behavior.
Core creation also explicitly queries/enables dynamic rendering, synchronization2
and timeline semaphores; a Vulkan version number alone is not the feature check.

Use binary acquire semaphores per frame slot and render-finished semaphores per
swapchain image. Track a presentation fence for each outstanding present and wait
for its reuse/destruction, independently of queue completion. Prefer one graphics/present family;
if distinct, use concurrent sharing for swapchain images only. Ordinary resources
remain exclusive. Present fences protect resource recycling, not exact display time.

Window presentation mode changes are validated against the selected surface when
requested. A supported request is applied at the next nonzero frame boundary.
The current generation supplies the effective mode. When there is no generation,
there is no effective mode. An unavailable mode is rejected with `Unsupported`.
Offscreen rendering has no presentation mode.

| State/event                       | Required behavior                                                                                           |
|-----------------------------------|-------------------------------------------------------------------------------------------------------------|
| Ready                             | Accept updates, uploads, and frames                                                                         |
| Zero framebuffer extent           | Suspended: no acquire, frame work or zero-sized attachments; keep processing events                         |
| Acquire timeout/not-ready         | Return a skipped-frame result; no fictitious completion point or consumed frame slot                        |
| Acquire out-of-date               | RecreatePending; no acquired image or frame work assumed                                                    |
| Acquire suboptimal                | Finish the acquired frame, then request recreation                                                          |
| Present out-of-date/suboptimal    | Preserve the already submitted completion point and presentation record; recreate at the safe boundary      |
| Surface lost                      | Stop window work and report the error; automatic platform-surface recovery is not a version-one requirement |
| Frame recording or submit failure | Do not present output from an unsubmitted frame; follow the frame cleanup path below                        |
| Device loss                       | Faulted: stop all new GPU work; no transparent device reconstruction                                        |

At recreation, drain the relevant `CompletionPoint`s and outstanding presentation fences;
administrative waiting is allowed. Build replacement attachments and swapchain,
then publish a complete usable generation. Calling `vkCreateSwapchainKHR` with an
old swapchain retires the old chain even when replacement fails. After such a
failure, release its drained resources and retry with no old swapchain handle.
A failure during surface checks keeps the existing generation owned.

If a frame aborts after acquire but before its normal submission, consume the
acquire semaphore in a cleanup submission when the device is healthy, wait for
that submitted completion, and release the unused image through maintenance1.
Once that cleanup submission commits, retain the acquired image index and
completion until release succeeds; `drain()` must finish this release before it
can report success. If the release call returns an error, its effect is unconfirmed:
keep the generation undrained rather than reporting success or issuing the release
again. Track whether acquire was already consumed; never wait on a binary semaphore
twice.
For present errors, distinguish an enqueued request (including out-of-date/surface-lost)
from a failure to enqueue: only the former has a presentation completion producer.
If no present was enqueued, destroy/replace the unused signaled render-finished
semaphore after its GPU producer completes and release the image. Retain this
recovery across a timeout or semaphore-creation error, and do not signal the old
semaphore again without a consuming wait or wait on a nonexistent present fence.

References: [presentation semaphore lifetime](https://docs.vulkan.org/guide/latest/swapchain_semaphore_reuse.html),
[presentation fences](https://docs.vulkan.org/refpages/latest/refpages/source/VkSwapchainPresentFenceInfoKHR.html),
[present error semantics](https://docs.vulkan.org/refpages/latest/refpages/source/vkQueuePresentKHR.html),
[unused-image release](https://docs.vulkan.org/refpages/latest/refpages/source/vkReleaseSwapchainImagesKHR.html),
[swapchain creation](https://docs.vulkan.org/refpages/latest/refpages/source/VkSwapchainCreateInfoKHR.html).

## Required evidence

- Delete an entity and release its last application resource handle while frames are in flight.
- Edit shared and cloned materials without overwriting a preceding frame's data.
- Repeatedly resize/minimize/restore and recreate GPU resources; release imported
  CUDA buffers only after their last use is established by the handoff contract.
- Shut down with pending uploads and frame work, then with external work after the
  handoff task defines its retirement point.
- Exercise failed creation and failed replacement without leaking handles or publishing invalid state.
- Run GPU validation and inspect retirement/completion ordering; CPU tests alone cannot establish it.
- Check allocator split/coalesce/alignment/overflow and failed growth without Vulkan;
  verify actual memory types, atom boundaries, dedicated requirements and allocation
  counts on GPU. Record peak retained staging/descriptor capacity.
- Verify swapchain-maintenance availability on Windows and Linux; inject post-acquire
  abort and present/recreate failure paths, not only successful resize.

References: [Vulkan synchronization examples](https://docs.vulkan.org/guide/latest/synchronization_examples.html),
[buffer destruction requirements](https://docs.vulkan.org/refpages/latest/refpages/source/vkDestroyBuffer.html),
[Vulkan-Hpp](https://github.com/KhronosGroup/Vulkan-Hpp).
