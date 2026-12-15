# Create a buffer

## Goal and boundary

An application requests fixed-size, ordinary GPU buffer storage by calling
`ResourceManager::createBuffer(BufferDesc)`. This implemented flow ends with a published
`Buffer` or an error. It may allocate host/device memory, but submits no GPU work
and does not wait for GPU completion. Initial bytes are **undefined**; uploading and
synchronizing future uses are separate operations.

**Panda** owns native creation, memory selection, binding and cleanup. **The application**
chooses size, usage and memory intent, and keeps `Engine` alive for every buffer owner.
The [resource contract](../design/contracts/resources.md#allocation-uploads-and-descriptors)
defines shared allocation and publication guarantees.

| Boundary          | Meaning                                                                              |
|-------------------|--------------------------------------------------------------------------------------|
| Trigger and input | Application calls `ResourceManager::createBuffer` with a `BufferDesc`                        |
| Successful end    | A `Result<Buffer>` containing an owning, memory-bound `Buffer`                       |
| Failure end       | A returned `Error` with no new `Buffer`, or a fatal caller-contract violation        |
| Outside this flow | Uploading bytes, submitting GPU work, synchronization of later uses and CUDA sharing |

## Preconditions

1. **Engine.** Use a live `Engine` and serialize creation with its other
   operations on the Engine execution thread.

## Main flow

1. **Request.** The application calls `ResourceManager::createBuffer(description)`.
2. **Release completed upload resources.** `ResourceManager` calls
   `UploadManager::collect()` before creating the buffer. [UC Reclaim completed upload packets](reclaim-completed-uploads.md)
   explains which packets can be released; an empty pending list returns immediately.
3. **Validate.** `BufferResource::create` checks that size is nonzero, usage is
   nonempty and supported, and memory intent is `Device`, `Upload` or `Readback`
   before native buffer creation. `BufferUsage` supports transfer-source buffers
   for readback/copy operations, transfer-destination buffers for uploads, and
   storage buffers for external compute access. These usages may be combined;
   `None` and unknown bits are rejected.
4. **Create native storage object.** A native Vulkan buffer is created and
   adopted into unpublished `BufferResource` state. It is not yet memory-bound.
5. **Allocate.** `BufferResource::bind` queries ordinary and dedicated memory
   requirements, translates memory intent to required/preferred properties and
   calls `MemoryPool::allocate`. The returned `MemoryAllocation` is moved into
   the resource. [UC Allocate a compatible device-memory range](allocate-memory-range.md)
   explains type selection, range reuse, block growth and dedicated fallback;
   pool policy remains in the
   [allocation contract](../design/contracts/resources.md#allocation-uploads-and-descriptors).
6. **Bind.** `bindBufferMemory2` binds the buffer at the allocation's offset.
7. **Publish.** Only after successful binding does `ResourceManager` wrap the
   shared resource state in a public `Buffer` and return it.

```mermaid
sequenceDiagram
    participant A as Application
    participant C as ResourceManager
    participant U as UploadManager
    participant R as BufferResource
    participant P as MemoryPool
    participant V as Vulkan device
    A ->> C: Step 1 - createBuffer(description)
    C ->> U: Step 2 - collect()
    Note over C,U: Step 2 - UC Reclaim completed upload packets
    U -->> C: Success or backend error
    C ->> R: Step 3 - BufferResource::create(...)
    Note over R: Validate description before creating a native buffer
    R ->> V: Step 4 - createBuffer(...)
    V -->> R: Native buffer
    Note over R: Unpublished state owns the native buffer
    R ->> V: Step 5 - getBufferMemoryRequirements2(...)
    V -->> R: Memory and dedicated requirements
    R ->> P: Step 5 - allocate(request)
    Note over R,P: Step 5 - UC Allocate a compatible device-memory range
    P -->> R: MemoryAllocation ownership
    R ->> V: Step 6 - bindBufferMemory2(...)
    V -->> R: Success
    R -->> C: Shared resource state
    C -->> A: Step 7 - Result containing Buffer
```

## Notes

**Publication guarantee.** The *publication point* is Step 7: no application handle escapes
before allocation and binding succeed. Earlier native success does not imply operation success.

**Upload collection.** Every successful Engine owns an `UploadManager`. Step 2
therefore uses the same manager before or after the first upload batch; with no
pending packets, collection returns without querying the timeline.

**Memory selection.** `BufferDesc::memory` tells Panda which memory properties to
require and prefer. `Upload` and `Readback` require memory that
Vulkan allows the CPU to access. The returned `Buffer` is still an owning handle,
not a CPU pointer; Panda's current public API writes buffer data through `UploadBatch`.

**Safe updates.** If the GPU is still reading a buffer, overwriting its bytes can
change the data underneath that work. Updates must be ordered after the earlier
GPU reads. Choosing `Upload` or `Readback` does not establish that ordering; the
[resource synchronization contract](../design/contracts/resources.md#lifetime-is-not-synchronization)
defines this separate obligation.

| Memory intent | Required property | Preferred property          |
|---------------|-------------------|-----------------------------|
| `Device`      | Device-local      | None beyond the requirement |
| `Upload`      | Host-visible      | Host-coherent               |
| `Readback`    | Host-visible      | Host-cached                 |

A preferred property helps select memory; it is not an additional mandatory
capability. The actual type must also satisfy the native buffer's requirements.

## Ownership after success

```mermaid
flowchart TD
    C["Engine / Impl"] -->|owns| P["MemoryPool"]
    C -->|owns| D["Vulkan device"]
    A["Application Buffer"] -->|shared owner| R["BufferResource"]
    B["Copied Buffer"] -->|shared owner of the same state| R
    R -->|owns| V["Native buffer owner"]
    R -->|owns| M["MemoryAllocation"]
    R -.->|borrows| P
    M -.->|borrows pool ; owns a reserved range by id|P
P -->|owns|K["MemoryBlock objects and device-memory allocations"]
```

Copying a `Buffer` retains the same state rather than allocating or copying buffer bytes.

**Lifetime requirement.** No owning edge links `Buffer` to `Engine`. `Engine` must outlive all these handles;
moving `Engine` preserves its stable internal services. Releasing one `Buffer` only
drops one shared owner. Once no owner remains, `BufferResource` destroys the native
buffer before releasing its range; [UC Return a resource memory range](release-memory-range.md)
explains how that range returns to the pool. Submitted uses can retain additional owners;
their retention is outside this creation flow and follows the
[resource lifetime contract](../design/contracts/resources.md#frame-contexts-and-retirement).

## Variants and errors

|                  | Point and condition                          | Response                                                                                                                | Resulting state and next action                                                                                                         |
|------------------|----------------------------------------------|-------------------------------------------------------------------------------------------------------------------------|-----------------------------------------------------------------------------------------------------------------------------------------|
| **Error&nbsp;1** | Step 1: manager requested from a moved-from `Engine` | Checked fatal diagnostic                                                                                         | No recoverable return; use a live `Engine`                                                                                             |
| **Error&nbsp;2** | Step 2: upload collection fails              | Propagate its error before attempting resource creation                                                                 | No new buffer; follow the error's recovery category, not unconditional retry                                                            |
| **Error&nbsp;3** | Step 3: invalid size, usage or memory intent | Return `InvalidArgument` or `Unsupported`                                                                               | No new native buffer; correct size, usage or intent                                                                                     |
| **Error&nbsp;4** | Step 4: native creation fails                | Convert native status to Panda `Error`; do not adopt failed output                                                      | No published resource; inspect error category and native diagnostics                                                                    |
| **Error&nbsp;5** | Step 5: allocation fails                     | Destroy the unpublished native buffer and propagate allocation error                                                    | No new handle or retained range for this request; existing resources remain owned; retry only if the cause is resolved                  |
| **Error&nbsp;6** | Step 6: binding fails                        | [Destroy the buffer, then release its allocation](#error-6---cleanup-after-binding-failure); propagate the native error | No published handle; memory-pool cache/accounting need not return to their exact starting values; further use depends on error category |

**Errors 2–6** return errors through `Result`; that does not mean every category permits
recovery on the same `Engine`. **Error 1 is fatal.** Catastrophic host allocation failure
follows the [shared error policy](../design/contracts/resources.md#errors).

### Error 6 - Cleanup after binding failure

**Entry state.** Steps 1–5 completed. The unpublished `BufferResource` owns a native buffer and a
`MemoryAllocation`. The bind call at Step 6 failed. No work was submitted by this operation
and no public `Buffer` exists. This path needs no GPU completion wait.

```mermaid
sequenceDiagram
    participant A as Application
    participant C as ResourceManager
    participant R as BufferResource
    participant M as MemoryAllocation
    participant P as MemoryPool
    participant V as Vulkan device
    V -->> R: Error 6 - bindBufferMemory2 failed
    Note over R: bind() returns an error, create() releases unpublished state
    R ->> V: Destroy native buffer
    R ->> M: Release allocation owner
    M ->> P: Return allocation range
    Note over M,P: UC Return a resource memory range
    R -->> C: Error, no shared resource published
    C -->> A: Result containing Error
```

[UC Return a resource memory range](release-memory-range.md) explains the empty-block
policy after this cleanup. The native error category/status survives propagation.

## Outcomes

**Success.** A copyable `Buffer` owns fixed-size, memory-bound storage with **undefined contents**. No completion token
is needed for creation because no work was
submitted. The application must initialize contents before reads and release every
owner before `Engine` destruction.

**Failure.** Recoverable creation failure publishes no handle and releases temporary resource
owners. It does not roll back unrelated completed-upload collection or promise
byte-for-byte restoration of pool caches, nor recover a lost device.

## Minimal storage-buffer recipe

```cpp
const auto buffer = panda::expect(engine.getResourceManager().createBuffer({
    .size = 4096,
    .usage = panda::BufferUsage::Storage | panda::BufferUsage::TransferDestination}),
    "Create storage buffer");
```

This allocates storage only; its initial bytes are undefined. Use the separate
[upload flow](upload-buffer.md) to initialize it before GPU reads.

## Related information

- [Ownership](../design/contracts/resources.md#ownership),
  [lifetime versus synchronization](../design/contracts/resources.md#lifetime-is-not-synchronization),
  and [allocation and uploads](../design/contracts/resources.md#allocation-uploads-and-descriptors)
  define the shared guarantees.
- [UC Reclaim completed upload packets](reclaim-completed-uploads.md) explains the
  shared collection performed before this allocation.
- [UC Allocate a compatible device-memory range](allocate-memory-range.md) explains
  the shared type-selection, reuse, growth and dedicated-allocation path.
- [Vulkan memory allocation](https://docs.vulkan.org/guide/latest/memory_allocation.html)
  explains device-memory allocation and why resources can share larger allocations.
- [vkBindBufferMemory2](https://docs.vulkan.org/refpages/latest/refpages/source/vkBindBufferMemory2.html)
  specifies native memory binding, including compatible memory types, size and offset
  requirements. Panda's Step 5 must obtain a range satisfying those requirements before Step 6.
- [vkDestroyBuffer](https://docs.vulkan.org/refpages/latest/refpages/source/vkDestroyBuffer.html)
  specifies native destruction and the requirement to finish submitted uses first.
  This creation flow submits no work; later users must satisfy that lifetime rule.
