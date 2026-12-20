# Compute and external buffer contract

This contract owns application-submitted Vulkan compute and optional CUDA
interoperability. Applications retain control of algorithms, schedules and
cross-API access.

## Responsibility boundary

The application owns its algorithms, simulation state, timestep, number of
simulation steps, and the point in its update loop when computation and rendering
are requested. Panda does not decide whether a simulation runs once per frame,
multiple times, or only when input changes.

Panda Core owns Vulkan resources and exposes a Vulkan compute submission API plus
generic external-buffer memory handles and GPU ownership handoffs through
`ExternalBufferManager`. It does not name CUDA types or require CUDA. `Panda::Cuda`
is an optional add-on that matches a CUDA device to the selected Vulkan device and
imports a compatible buffer. Other adapters may use the same external-buffer
contract when their import API accepts the platform's supported opaque FD or Win32
handle type.
Panda does not expose native Vulkan device or queue handles; applications submit
work through its services and use `DeviceInfo` for identity and diagnostics.

Do not add a persistent callback registry, per-frame compute scheduler, entity-based
compute system, or general task graph. The application explicitly submits bounded
work from its update phase before rendering, then chooses when to submit another
batch.

## Vulkan compute submission

`ResourceManager::createComputeProgram` creates an Engine-bound Vulkan compute
pipeline from `ComputeProgramDesc::compute`. Reflection verifies that the module
contains a compute entry point. Compute programs have their own storage-buffer
descriptor layout; they do not inherit graphics material or shadow bindings.
`ComputeResources` binds same-Engine `BufferRange` values by reflected GLSL
instance name. Compute batch creation checks compute-specific usage, ownership,
range, alignment and descriptor rules.

`ComputeManager::createBatch(program, resources)` validates the bindings and captures
the program version for one deferred submission. Its move-only `ComputeBatch` stores
the program, resource handles and CPU commands while borrowing the Engine.
`setPushConstants` copies bytes matching the reflected size of the program's optional
push-constant block. `dispatch(x, y, z)` validates the application-selected Vulkan
workgroup counts and records them in the CPU command list. These operations do not
create or record a Vulkan command buffer.

`ComputeBatch::submit()` requires at least one dispatch, then creates the native
command buffer, records dispatches and memory barriers, and submits them to the
Engine's serialized graphics/compute queue. An empty batch returns `InvalidArgument`.
A failure before queue acceptance leaves the CPU command list available for retry;
success consumes the batch and returns a `CompletionPoint`. Destroying an unsubmitted
batch discards its commands without GPU work. Engine destruction with a live compute
batch is fatal.

After queue acceptance, the Engine retains the program version, bound buffers,
descriptors and command resources through that completion point. A compute-write
memory barrier orders each dispatch before later compute or graphics shader accesses
on the same queue. Applications submit their compute update before `beginFrame` or
`render`; this needs no CPU wait.
The first version uses storage buffers, one optional push-constant block and
application-selected dispatch counts.

## Current external-buffer behavior

`EngineOptions::ExternalMemorySupport` is `Disabled` by default. `Optional` enables
the platform external-memory extension when available; `Required` returns
`Unsupported` when the selected Vulkan device cannot enable it. This option has no
CUDA dependency. With `Optional`, the application reads
`Engine::getFeatures().externalMemoryExportEnabled` immediately after creation:
`true` means external-memory export was enabled for that Engine; `false` means to
choose another path before accessing `Engine::getExternalBufferManager()` or
allocating a shared buffer. That getter is a fatal contract violation when the
feature is false. `Required` fails Engine creation instead of returning `false`.

The flag describes Engine-level Vulkan export setup only. Support for an individual
buffer usage is queried when that buffer is requested. CUDA applications can also
create `Session` before allocating buffers; failure to match the selected Vulkan
device is reported then, so they can select an application-owned fallback early.
`EngineFeatures::externalSemaphoreExportEnabled` separately reports whether the
Engine can export the opaque timeline semaphore handle used by the handoff. Memory
export remains usable when semaphore export is unavailable: callers may create and
import the memory-only buffer, but must not call `releaseToExternal` or
`acquireFromExternal` unless this separate feature is true. Those handoff calls are
fatal contract violations when the feature is false.

`ExternalBufferManager::createBuffer(BufferDesc)` validates the request, checks
export support for the requested Vulkan usage, creates a device-local buffer backed
by one dedicated allocation, binds it at offset zero and exports the platform
allocation handle. The resulting `ExternalBuffer` owns the Vulkan `Buffer` and
move-only memory and optional semaphore handle owners, plus the logical size,
allocation size and Vulkan device UUID. `getMemoryHandle()` and
`getSemaphoreHandle()` borrow const views; `takeMemoryHandle()` and
`takeSemaphoreHandle()` transfer typed ownership without invalidating the Vulkan
buffer. A transferred handle remains valid independently of the `ExternalBuffer`.
When `EngineFeatures::externalSemaphoreExportEnabled` is true, the buffer has a
paired timeline semaphore with initial value 0. The semaphore handle can be absent
on devices without export support. Ordinary `ResourceManager::createBuffer`
resources remain non-exportable.

`Panda::Cuda::Session::create(const DeviceUuid&)` copies the selected device
identity, matches a CUDA device and creates one non-blocking stream.
It does not borrow or retain an Engine. After all imported buffers are released,
the session may outlive the Engine. `Session::importBuffer(ExternalBuffer)`
imports and maps the dedicated allocation once, and imports the paired timeline
semaphore when one is present. `SharedBuffer` retains the imported allocation
and semaphore, its Vulkan buffer and the CUDA session; the originating Engine must
outlive each shared-buffer copy, and `close()` reports `ResourcesInUse` while those
owners remain alive. On Linux, successful FD import transfers handle ownership to
CUDA; on Windows, `SharedBuffer` retains the typed HANDLE owner until it is
released. CUDA destroys the imported semaphore when the last shared-buffer owner
is released.

`ExternalBufferManager::releaseToExternal(Buffer)` requires
`externalSemaphoreExportEnabled` and records a Vulkan queue-family
release and signals the paired timeline semaphore. It returns a move-only
`ExternalBufferRelease` token tied to that Engine, buffer and cycle. Its
`getWaitValue()` is the Vulkan signal value; `getSignalValue()` is the next value
for the external adapter. `SharedBuffer::submitWork(release, callback)` checks
the token's buffer and cycle, queues a CUDA wait for the token's wait value, invokes
the callback with the matched session's `cudaStream_t`, a borrowed `std::byte*`
device address and the logical buffer size, then signals the token's signal value.
Keep buffer access on the supplied stream so the two semaphore operations order the
application's work. The mapping and stream are borrowed only for the callback; the
shared buffer retains their owners while alive. The method reports enqueue
completion, not GPU completion, and performs no CPU or device-wide wait. Its result
contains the callback enqueue result; the next signal value is on the token.

`ExternalBufferManager::acquireFromExternal(release)` requires
`externalSemaphoreExportEnabled` and queues the external signal
wait and matching Vulkan acquire, consumes the token only after Vulkan accepts the
submission and returns its `CompletionPoint`. A generic adapter must queue the
token's signal before acquire; the token proves buffer/cycle identity and values,
not execution on the foreign queue. A generic adapter must not acquire after its
signal enqueue fails. CUDA receives a mutable token so it can fault the cycle if a
wait was accepted but its signal enqueue fails; a wait enqueue failure leaves the
token retryable. If its callback reports an error after a successful signal,
reacquire with the same token before handling that error. There is no automatic
recovery from a missing external signal.
Neither Vulkan handoff waits on the CPU. Calls reject ordinary or foreign-Engine
buffers with `InvalidArgument`; origin is checked by memory-pool identity, even
when two Engines select the same Vulkan device. If the Engine-wide semaphore
feature is disabled, calling either handoff method is a fatal contract violation.
If the feature is enabled but a particular buffer has no paired semaphore, that
resource-specific condition returns `Unsupported` after origin validation. The
Buffer view can come from either `ExternalBuffer` or `SharedBuffer`, so ownership
can be reacquired after import. Submissions for a shared buffer must be serialized.

## Required synchronization contract

Before any external backend writes a buffer, all earlier Vulkan readers and writers
must complete and the required memory visibility and queue-family ownership must be
established. Before Vulkan reads it again, the external write must complete and its
results must be visible to Vulkan. The reverse direction is required when Vulkan
writes data later consumed by the external backend. Rendering includes every pass
that reads the resource, including shadows.

## Build and capability boundary

- With CUDA disabled, CMake does not discover the CUDA toolkit or add CUDA headers
  and libraries to Panda Core.
- Vulkan compute dispatch remains available with CUDA disabled.
- With CUDA enabled, runtime/device absence is reported by the optional add-on and
  does not make ordinary Vulkan rendering unavailable.
- Unsupported external handle or usage combinations return `Unsupported`; there is
  no silent host-copy fallback or runtime device migration.
- Sharing buffers is the initial scope. External images, device groups and a
  generic render hardware interface are out of scope.

## Verification

Recurring dispatch and external-handoff checks are defined in
[quality](../../development/quality.md#tests-and-evidence). Record actual runs and
hardware/environment-specific results with the change or CI history.

## References

- [Resource ownership](resources.md#ownership) explains Engine and resource
  lifetimes.
- [Resource allocation](resources.md#allocation-uploads-and-descriptors) explains
  why exportable allocations are dedicated and not suballocated from shared blocks.
- [CUDA external resources](https://docs.nvidia.com/cuda/cuda-runtime-api/group__CUDART__EXTRES__INTEROP.html)
  describes CUDA's platform import and destruction requirements.
