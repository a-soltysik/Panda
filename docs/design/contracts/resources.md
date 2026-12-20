# Resource and frame contract

This contract owns resource lifetime, publication, allocation, upload,
synchronization and failure boundaries.

## Ownership

- `Engine` is the concrete, move-only shutdown owner for headless or window-enabled
  state. It must remain alive while its resource handles, upload batches and borrowed
  services are used. A CPU-only `Scene` can exist without an Engine; any Engine-created
  handles it stores still require their Engine to remain alive.
- Operations on one Engine are serialized. Resource handles remain bound to their
  creating Engine; equal device IDs do not make resources from separate Engines
  interchangeable.
- Moving Engine preserves its heap-owned state, service addresses, resource
  handles and issued completion points. Borrowed service references remain usable
  while the moved-to Engine lives; they do not outlive that owner.
- A scene owns its entities and components. An entity reference contains scene
  identity and a generation-aware identifier; copying it does not keep an entity alive.
- GPU resource handles own shared resource state but do not extend Engine lifetime.
- Copies of `Mesh`, `Texture`, `Buffer`, `OffscreenTarget`, `GraphicsProgram` and
  `ComputeProgram` compare and hash by resource identity. Empty handles compare equal
  only within their own type. Resource IDs exposed by handles are process-local and
  return zero for an empty handle; equality does not use resource contents or only a
  device UUID. Reloading a `GraphicsProgram` keeps its identity.
- Frame preparation/submission retains the resources it needs until their final GPU
  use completes. Removing an entity changes future frames, not already submitted work.

The normal application owner establishes a clear RAII shutdown order. Callers release
their Panda handles before Engine destruction; they do not manually destroy Vulkan
objects in dependency order. Engine destruction drains submitted work and may wait
for it; per-object destruction must not turn into a global device idle. Destroying
Engine with an unsubmitted upload batch or live Buffer, Texture, Mesh or OffscreenTarget
is a checked fatal contract violation.

## Lifetime is not synchronization

A shared handle prevents premature destruction. It does not make concurrent writes
safe. Renderer-owned camera, transform, light and material data must use frame-safe
storage or an equivalent update policy.

A `CompletionPoint` is an opaque, Engine-scoped value on the graphics/compute queue.
The Engine issues it only after the queue accepts a submission; observing it complete
means queue work through that value finished. A timeout is not completion. Empty or
foreign-Engine tokens are invalid, a token remains valid across an Engine move, and
it can only be used while its Engine is alive. It owns neither the Engine nor the
resources used by the submission. Queue completion does not mean that a swapchain
image finished presentation: presentation fences retire each image independently.

External-memory handles grant another API access to an allocation but do not order
GPU reads and writes. The [compute contract](compute.md) owns external-buffer
ownership and timeline handoff. CPU updates and uploads also need an explicit
staging and visibility policy; mapping memory does not permit overwriting data still
in use.

## Frame contexts and retirement

The initial design has two frame contexts. Before reusing one, wait only for the
completion that protects that context's command and transient resources. Frame
context count is not assumed to equal swapchain image count.

Resource destruction may enqueue deferred retirement. Reclaim an allocation only
after all relevant GPU uses are complete, including external work whose output is
not displayed. Track actual use, not only the last presentation.

Avoid routine `vkDeviceWaitIdle`, `vkQueueWaitIdle`, or CUDA stream/device-wide CPU
waits in rendering and interop. Administrative operations may block when documented.
See the [completion model](#lifetime-is-not-synchronization) and the
[compute contract](compute.md) for cross-API ordering.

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

Changing a scene's registered material affects every object that uses its ID.
Applications clone it when they need private parameters; per-instance tint does
not create another material.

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

A violated documented precondition is a fatal programmer contract violation,
checked with `panda::expect` in Debug and Release. It is not a recoverable `Result`
error. Use `Result<T>` for failures that can still occur after the caller meets
those preconditions, including backend/device failures and unsupported
resource-specific configurations. For optional Engine services, query
`Engine::getFeatures()` before access; a getter or operation guarded by that
discoverable capability uses `expect`, while unpredictable resource and runtime
failures remain recoverable.

For `Engine`, `Scene`, `Window`, `World`, `SceneBinding` and `UploadBatch`,
only `isValid()` is safe after a move. Every other operation on an invalid owner is
a fatal contract violation checked with `expect`, even when the signature returns
`Result`; normal destruction still releases the moved-from shell. A wrong-thread `Window` or `World` operation that returns
`Result` returns `InvalidArgument` before backend access; moving or destroying a
`Window` on the wrong thread is fatal. `GLFW_NOT_INITIALIZED` during a live Panda
session is fatal because it breaks the session's initialization guarantee.

Exceptions from `WindowSurface` operations invoked by Engine are converted to
`BackendFailure`. Its shutdown hook is `noexcept` and must not throw.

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

## Allocation, uploads, and descriptors

Public fields, supported values and overload behavior are documented with their
Doxygen declarations. This section keeps the guarantees that span resource flows.

GPU resource factories publish an owner only after required native objects are ready.
Failure releases unpublished temporary state. Replacement is
transactional: prepare the replacement before publication, and keep the previous
state when preparation fails.

Public `BufferDesc::sizeBytes` selects payload size and usage; every public `Buffer` uses device-local
memory and exposes no mapping or direct CPU readback. Upload staging and readback
buffers use private backend memory policies.

An unsubmitted `UploadBatch` owns its staged writes and destination handles. Each
write snapshots caller data before returning; a failed write leaves earlier batch
writes unchanged. A mesh payload is queued as one logical write, so failure queues
neither its vertex nor index data. A successful `submit` consumes the batch after
queue acceptance and issues a `CompletionPoint`; recoverable failure publishes no
point and leaves the batch available to retry. The Engine retains command resources,
staging and destination owners until confirmed completion. Published sampled
textures are immutable; updates publish replacement handles.

Renderer parameter changes are copied into a frame slot that is safe to reuse.
In-flight frame data is never overwritten. Descriptor sets do not own their buffers
or images; submitted work retains the resources it references until completion.
Image layouts and visibility are tracked per mip and layer. A transition from
`UNDEFINED` is valid only when the previous contents are being discarded.

## Frame and window state

Two frame slots each own command pools/buffers, descriptor pools, transient
parameter storage, optional timestamp query pools, and retained work packets.
Frame-local data is reusable only after its slot has completed. Explicit upload
staging remains owned by its batch and submission until completion. Cross-API work
uses its external timeline semaphore and CUDA stream; it is not represented by Engine
`CompletionPoint`s. The [compute contract](compute.md) defines external ownership and
handoff ordering.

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
`render(view)` returns a `FrameResult` with a `FrameSubmission` and
`PresentationStatus::NotApplicable`. A `FrameSubmission` identifies accepted GPU
work and its effective rendering settings. `beginReadback(target, completion)`
accepts only a point covering that target's latest render and asynchronously submits
an image-to-buffer copy. It returns a move-only `ReadbackRequest` with the copy's
completion point. Observe the point through `SubmissionManager::pollCompletion()`
or `waitCompletion()`; `tryRead()` returns pixels when ready or an empty optional
while the copy is pending. Destroying an unread request does not wait: Engine
retains the copy resources until completion. Each Engine allows one active or
unfinished readback at a time; another request returns `ResourcesInUse` until the
active request is received or an abandoned copy completes. Engine must outlive the
request, and destruction with a live request is fatal.

`WindowRenderer::beginFrame(captureTarget)` uses the same frame scope to render
once to the window and capture target. When ImGui is enabled, the captured image
contains the tone-mapped scene before UI composition; the window still presents
the UI overlay. One Engine allows one open frame scope across both renderers.
Beginning another returns `ResourcesInUse`. Rendering or discarding the scope
releases that reservation. Destroying Engine with an open scope is fatal.

When `EngineOptions::enableImGui` is selected, either renderer's `beginFrame()` also
starts the Engine-owned ImGui frame. `RenderFrame::render(view)` finalizes its draw
data before scene submission. Destroying the frame without rendering discards the
pending UI frame and draw data without acquiring a swapchain image.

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

## Verification

Recurring checks for resource lifetime, allocation, synchronization and failure
paths are defined in [quality](../../development/quality.md#tests-and-evidence).
Record run-specific results with the change or CI history.

References: [Vulkan synchronization examples](https://docs.vulkan.org/guide/latest/synchronization_examples.html),
[buffer destruction requirements](https://docs.vulkan.org/refpages/latest/refpages/source/vkDestroyBuffer.html),
[Vulkan-Hpp](https://github.com/KhronosGroup/Vulkan-Hpp).
