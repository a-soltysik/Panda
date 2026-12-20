# Create and import an external buffer

## Goal and boundary

The application creates a device-local Vulkan buffer that can be shared with
another GPU API and, when it chooses CUDA, imports the allocation into a matching
CUDA session. This flow ends when the application has a live `SharedBuffer`.
It does not submit work to either API. Repeated use is covered by
[UC Alternate Vulkan and CUDA work on a shared buffer](alternate-shared-buffer-work.md).

**The application** chooses the buffer description and whether to use CUDA. **Panda Core** creates the Vulkan resource
and exports platform handles without
depending on CUDA. **`Panda::Cuda`** matches the Vulkan device and imports the
allocation and, when available, its paired timeline semaphore.

| Boundary          | Meaning                                                                                 |
|-------------------|-----------------------------------------------------------------------------------------|
| Trigger and input | Application has a live Engine and requests a shareable buffer                           |
| Successful end    | A SharedBuffer retains the Vulkan resource and CUDA mapping; Vulkan owns the buffer |
| Failure end       | An error is returned and no partially initialized wrapper escapes                       |
| Outside this flow | GPU work, ownership transfers, application compute policy                               |

## Main flow

1. **Check capabilities.** The application creates `Engine` with
   `EngineOptions::ExternalMemorySupport::Optional` and reads
   `engine.getFeatures()`. Without `externalMemoryExportEnabled` it uses its
   fallback. It checks `externalSemaphoreExportEnabled` separately because memory
   can be shared without a safe cross-API handoff.
2. **Check CUDA availability.** When the application selects CUDA, it may call
   `panda::cuda::queryAvailability()` before matching devices. The query invokes
   `cudaGetDeviceCount()` and may initialize the Runtime or block. `Available`
   allows setup to continue; `NoDevice` and `NoDriver` are ordinary results, while
   another Runtime status returns an error carrying its native code. This check
   does not establish a Vulkan/CUDA device match.
3. **Match CUDA.** For the CUDA path, the application calls
   `Session::create(engine.getDeviceInfo().deviceUuid)` before allocating.
   The session selects the matching CUDA device and creates its stream.
4. **Request a buffer.** After confirming `externalMemoryExportEnabled`, the
   application borrows `engine.getExternalBufferManager()` and calls
   `createBuffer`. Core validates size, usage and device-local memory intent
   before creating native resources.
5. **Create and export.** Vulkan creates a buffer with a dedicated allocation and
   exports its memory handle. Core marks the resource as exportable. When supported,
   it also exports and retains a paired timeline semaphore.
6. **Import and retain.** The application moves the `ExternalBuffer` into
   `Session::importBuffer`. CUDA takes the typed OS handles, imports and maps
   the allocation; when present,
   it also imports the paired semaphore. The resulting `SharedBuffer` retains
   the resource, mapping and session. Vulkan still owns the buffer, and no GPU work
   has been queued.

```mermaid
sequenceDiagram
    participant A as Application
    participant C as Engine
    participant F as CUDA facade
    participant X as ExternalBufferManager
    participant E as ExternalBufferInterop
    participant B as BufferResource
    participant M as MemoryPool
    participant V as Vulkan device
    participant S as Session
    participant R as CUDA Runtime
    A ->> C: Step 1 - create Engine with optional external support
    C ->> V: Step 1 - query and enable memory and semaphore export
    C -->> A: Step 1 - return device capability flags
    opt Application preflights CUDA availability
        A ->> F: Step 2 - queryAvailability()
        F ->> R: Step 2 - cudaGetDeviceCount()
        R -->> F: Step 2 - success with a positive device count
        F -->> A: Step 2 - Availability::Available
    end
    A ->> S: Step 3 - create(Engine DeviceInfo UUID)
    S ->> R: Step 3 - match device UUID and create stream
    R -->> S: Step 3 - matching CUDA session
    S -->> A: Step 3 - return Session
    A ->> C: Step 4 - getExternalBufferManager()
    C -->> A: Step 4 - borrowed manager
    A ->> X: Step 4 - createBuffer(description)
    X ->> E: Step 4 - validate exportable description
    E ->> V: Step 5 - check export support for requested usage
    E ->> B: Step 5 - create exportable buffer
    B ->> V: Step 5 - create Vulkan buffer
    B ->> M: Step 5 - allocate dedicated device-local memory
    M ->> V: Step 5 - allocate and bind memory
    E ->> V: Step 5 - export memory handle
    opt Semaphore export is supported
        E ->> V: Step 5 - create and export timeline semaphore
    end
    E ->> B: Step 5 - mark resource exportable and retain optional semaphore
    E -->> A: Step 5 - publish ExternalBuffer and exported handles
    A ->> S: Step 6 - importBuffer(ExternalBuffer)
    S ->> R: Step 6 - import allocation and map buffer range
    opt Paired semaphore is available
        S ->> R: Step 6 - import timeline semaphore
    end
    S -->> A: Step 6 - return SharedBuffer with Vulkan ownership
```

## Notes

**Ownership.** `Engine` must outlive the `ExternalBuffer` and every copied
`Buffer` it returns. `SharedBuffer` retains the imported allocation, optional
semaphore and CUDA session. `Session::close()` returns `ResourcesInUse` while
a shared-buffer owner remains. Linux transfers imported allocation and semaphore
FDs to CUDA on successful import; Windows retains exported HANDLEs under Panda's
RAII owners.

**Device identity.** Engine queries the physical-device UUID once during creation
and stores its copy in `DeviceInfo`. Every exported buffer carries that same UUID,
so CUDA matching uses the identity already reported by the Engine. `Session`
copies this UUID and does not retain the Engine; it may remain alive after Engine
destruction once all imported shared buffers have been released.

**CUDA availability.** `queryAvailability()` reports the Runtime's device-count
result at query time; it does not match that device to Vulkan or guarantee later
imports or launches. `Session::create()` performs the UUID match before buffer
allocation.

**Engine ownership.** The external-buffer manager checks the buffer's memory-pool
identity before handoff. A buffer from another Engine remains foreign even when both
Engines use the same Vulkan device.

**Semaphore support.** An allocation can be imported even when no paired semaphore
was exported. Such a buffer cannot use
[UC Alternate Vulkan and CUDA work on a shared buffer](alternate-shared-buffer-work.md);
that flow requires the timeline semaphore.

|                    | Point and condition                                             | Response                                                                                          | Resulting state and next action                                               |
|--------------------|-----------------------------------------------------------------|---------------------------------------------------------------------------------------------------|-------------------------------------------------------------------------------|
| **Variant&nbsp;1** | Step 1: optional external-memory support is unavailable         | Engine creation succeeds and reports export disabled                                              | Use the application's fallback before requesting a shared buffer              |
| **Variant&nbsp;2** | Step 1: memory export is available but semaphore export is not  | Buffer creation and memory import remain available; handoff calls violate their fatal precondition | Use memory-sharing only; do not submit cross-API work                         |
| **Variant&nbsp;3** | Step 2: CUDA Runtime reports `NoDevice` or `NoDriver`           | Return the ordinary availability result                                                            | Do not create a CUDA session or shared buffer; follow the application's backend policy |
| **Error&nbsp;1**   | Step 1: required Engine/device initialization fails             | Return the initialization error                                                                   | No Engine or external buffer is published; choose a compatible runtime/device |
| **Error&nbsp;2**   | Step 2: CUDA availability query returns another Runtime status  | Return an error carrying its native status                                                       | No CUDA session or buffer is created; diagnose the status before choosing whether to continue |
| **Error&nbsp;3**   | Step 3: no CUDA device matches the Engine device UUID            | Return `Unsupported`                                                                              | No CUDA session is published; use the application's fallback                  |
| **Error&nbsp;4**   | Step 4: size, usage or memory intent is invalid                 | Return the validation error before native buffer creation                                         | No native resource is published; correct the description                      |
| **Error&nbsp;5**   | Step 5: requested memory usage or handle cannot be exported     | Return `Unsupported` and release unpublished state                                                | No ExternalBuffer is published; choose a supported usage/device               |
| **Error&nbsp;6**   | Step 5: timeline semaphore creation or export fails             | Return the Vulkan error and release unpublished resources                                         | No ExternalBuffer is published; inspect the native failure before retrying    |
| **Error&nbsp;7**   | Step 6: CUDA import or mapping fails                            | Return the CUDA error and release partial imports                                                 | No SharedBuffer is published; correct the reported cause                  |
| **Error&nbsp;8**   | Closing the CUDA session while a SharedBuffer owner remains | Return `ResourcesInUse`                                                                           | Session stays usable; release all shared-buffer owners before closing         |

**Success.** The application owns a SharedBuffer ready for a later handoff.
Its creation and import do not imply GPU work or completion.

**Failure.** Partial native resources are released before an error is returned.
Cleanup failures preserve the originating backend status where available.

## Related information

- [UC Alternate Vulkan and CUDA work on a shared buffer](alternate-shared-buffer-work.md)
  describes repeated Vulkan/CUDA use after this setup.
- [UC Create a buffer](create-buffer.md) covers ordinary Vulkan buffer creation.
- [Resource ownership](../design/contracts/resources.md#ownership) defines the
  Engine and resource lifetime requirements.
- [Compute and external-buffer contract](../design/contracts/compute.md) defines
  the API boundary for later CUDA work.
- The [package and toolchain contract](../design/package-and-toolchain.md#c23-and-cuda20-with-one-host-toolchain)
  defines the optional CUDA module and its Runtime boundary.
- The [compute example](../../examples/compute/README.md) shows its availability
  check, device match and shared-buffer setup.
- [CUDA external resources](https://docs.nvidia.com/cuda/cuda-runtime-api/group__CUDART__EXTRES__INTEROP.html)
  explains CUDA handle-import ownership and mapping.
