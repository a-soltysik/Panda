# Create a texture and its default view

## Goal and boundary

An application requests a fixed-size 2D GPU image or cubemap through
`ResourceManager::createTexture(TextureDesc)`. The implemented flow returns a copyable
`Texture` only after Panda has validated the request, created and bound the image,
and created its internal default image view. A cubemap is square, has six faces
and uses `Rgba16Float`; 2D textures support the public RGBA/BGRA 8-bit formats
and `Rgba16Float`. `TextureMipPolicy` selects one level, a supplied mip chain,
2D mip generation or specular-environment cubemap filtering. Initial texels are
**undefined**. Creation submits no GPU work and does not upload or initialize
contents.

`TextureDesc::extent` is a `glm::uvec2` in texels: `x` is width and `y` is
height. An empty extent component is rejected before native image creation.

**Panda** owns the native image, its memory range and the default view. **The application** chooses extent, format and
usage, and keeps `Engine` alive
for every `Texture` owner. The
[resource contract](../design/contracts/resources.md#allocation-uploads-and-descriptors)
defines shared allocation and publication guarantees.

| Boundary          | Meaning                                                                                     |
|-------------------|---------------------------------------------------------------------------------------------|
| Trigger and input | Application calls `ResourceManager::createTexture` with a `TextureDesc`                             |
| Successful end    | `Result<Texture>` contains a shared owner of a bound 2D image or cubemap and its internal default view |
| Failure end       | An `Error` is returned with no published `Texture`, or a fatal caller-contract violation    |
| Outside this flow | Uploading texels, submitting GPU work, later synchronization and texture sampling           |

## Preconditions

1. **Engine.** Use a live `Engine` and serialize creation with its other
   operations on the Engine execution thread.

## Main flow

1. **Request.** The application calls `ResourceManager::createTexture(description)`.
2. **Release completed upload resources.** `ResourceManager` calls
   `UploadManager::collect()` before creating the texture. [UC Reclaim completed upload packets](reclaim-completed-uploads.md)
   explains which packets can be released; an empty pending list returns immediately.
3. **Validate.** `TextureResource::create` requires a nonzero extent, a supported
   format and usage including `Sampled`, and a valid type/mip-policy combination.
   A cubemap must be square `Rgba16Float`; generated 2D mips support RGBA8/BGRA8 UNORM or sRGB,
   while generated specular-environment mips require a cubemap and nonzero sample
   count. Uploadable textures use both transfer-destination and sampled usage.
   The physical device is queried for the requested format/usage with optimal
   tiling, and the extent is checked against its limits.
4. **Create unpublished image.** Vulkan creates an optimal-tiled 2D image with
   one sample and undefined initial layout. A `Texture2D` has one layer; a
   cubemap has six cube-compatible layers. `SingleLevel` allocates one mip;
   other policies allocate the full chain.
5. **Allocate and bind.** `TextureResource` queries the image's ordinary and
   dedicated requirements and requests device-local memory from the image
   partition. [UC Allocate a compatible device-memory range](allocate-memory-range.md)
   returns an aligned range; the creator binds the image at its offset.
6. **Create the default view.** Vulkan creates an internal 2D or cube color
   image view spanning the allocated mip levels and, for a cubemap, all six faces.
7. **Publish.** Only after the view succeeds does `TextureResource` return its
   complete state. `ResourceManager` wraps it in the public `Texture` and returns
   it to the application.

```mermaid
sequenceDiagram
    participant A as Application
    participant C as ResourceManager
    participant U as UploadManager
    participant T as TextureResource
    participant P as MemoryPool
    participant V as Vulkan device
    A ->> C: Step 1 - createTexture(description)
    C ->> U: Step 2 - collect()
    Note over C,U: Step 2 - UC Reclaim completed upload packets
    U -->> C: Success or backend error
    C ->> T: Step 3 - create(description)
    T ->> T: Validate usage, format and extent
    T ->> V: Step 3 - query optimal format and usage support
    V -->> T: Supported properties and image limits
    T ->> V: Step 4 - createImage(...)
    V -->> T: Unpublished image
    Note over T: Owns the image while creation is incomplete
    T ->> V: Step 5 - getImageMemoryRequirements2(...)
    V -->> T: Memory and dedicated requirements
    T ->> P: Step 5 - allocate device-local image range
    Note over T,P: Step 5 - UC Allocate a compatible device-memory range
    P -->> T: MemoryAllocation ownership
    T ->> V: Step 5 - bindImageMemory2(...)
    V -->> T: Success
    T ->> V: Step 6 - createImageView(...)
    V -->> T: Default 2D or cube view
    T -->> C: Complete private resource state
    C -->> A: Step 7 - Result containing Texture
```

## Notes

**Publication guarantee.** Step 7 is the publication point. No `Texture` handle
escapes if validation, allocation, binding or view creation fails. An allocation
is not enough: the image must also be bound and have its default view.

**Default view.** `Texture` keeps the view private to the backend. It spans the
allocated mip levels and all cubemap faces. The public handle reports Panda's
format and usage values, but does not expose the native image or view. The public
format catalog includes RGBA/BGRA 8-bit UNORM and sRGB plus linear `Rgba16Float`;
renderer attachments use separate private native descriptions. See the
[rendering contract](../design/contracts/rendering.md#built-in-materials) for
mip-policy and environment-map requirements.

**Contents and lifetime.** Image creation does not initialize texels or enqueue
work. A copied `Texture` retains the same resource state; it does not copy image
contents. `Engine` must outlive every copy. The final owner must not release the
image while submitted work still uses it;
the [resource contract](../design/contracts/resources.md#frame-contexts-and-retirement)
and [UC Return a resource memory range](release-memory-range.md) define those boundaries.

## Variants and errors

|                  | Point and condition                                                                    | Response                                                                                                                | Resulting state and next action                                              |
|------------------|----------------------------------------------------------------------------------------|-------------------------------------------------------------------------------------------------------------------------|------------------------------------------------------------------------------|
| **Error&nbsp;1** | Step 1: manager requested from a moved-from `Engine`                                  | Checked fatal diagnostic                                                                                                | No recoverable result; use a live `Engine`                                  |
| **Error&nbsp;2** | Step 2: completed-upload collection fails                                              | Propagate its error before validating or creating the image                                                             | No new image; follow the error category rather than retrying unconditionally |
| **Error&nbsp;3** | Step 3: zero extent, empty usage, invalid texture type, nonsquare/non-`Rgba16Float` cubemap, or incompatible mip policy | Return `InvalidArgument` | No native image is created; correct the description |
| **Error&nbsp;4** | Step 3: unknown format or usage bit, or unsupported format/usage combination            | Return `Unsupported`                                                                                                    | No native image is created; choose a supported usage or format               |
| **Error&nbsp;5** | Step 3: extent exceeds the device limit or the support query fails                     | Return `InvalidArgument` for an excessive extent, otherwise the classified Vulkan error                                 | No native image is created; adjust the request or follow the reported error  |
| **Error&nbsp;6** | Step 4: native image creation fails                                                    | Convert the Vulkan status without adopting its failed output                                                            | No resource state or public handle is created                                |
| **Error&nbsp;7** | Step 5: memory allocation fails                                                        | Destroy the unpublished image and propagate the allocation error                                                        | No range or public handle escapes; existing live allocations remain owned    |
| **Error&nbsp;8** | Step 5: image binding fails                                                            | [Destroy the image, then release its range](#error-8---cleanup-before-publication); propagate the native error          | No `Texture` is published; the pool applies its empty-block policy           |
| **Error&nbsp;9** | Step 6: default view creation fails                                                    | [Destroy the image, then release its range](#error-8---cleanup-before-publication); do not adopt the failed view output | No `Texture` is published; the pool applies its empty-block policy           |

**Errors 2–9** return `Result` errors, but not every category permits recovery
on the same `Engine`. **Error 1 is fatal.** Host allocation failure follows
the [shared error policy](../design/contracts/resources.md#errors).

### Error 8 - Cleanup before publication

**Entry state.** Step 4 created an image held by unpublished `TextureResource`.
Depending on where creation failed, the pool may not have returned a range, or
the resource may already own a range that was bound to the image. No public
`Texture` exists and this operation submitted no GPU work.

```mermaid
sequenceDiagram
    participant C as ResourceManager
    participant T as TextureResource
    participant P as MemoryPool
    participant V as Vulkan device
    alt Step 5 allocation fails
        P -->> T: Error, no MemoryAllocation returned
        T ->> V: Destroy unbound image
    else Step 5 binding fails
        V -->> T: bindImageMemory2 error
        T ->> V: Destroy image
        T ->> P: Release MemoryAllocation
        P ->> P: Return allocation range
        Note over T,P: UC Return a resource memory range
    else Step 6 view creation fails
        V -->> T: createImageView error
        Note over T: Failed view output is not adopted
        T ->> V: Destroy image
        T ->> P: Release MemoryAllocation
        P ->> P: Return allocation range
        Note over T,P: UC Return a resource memory range
    end
    T -->> C: Error, no resource state published
```

[UC Return a resource memory range](release-memory-range.md) explains range release after
image destruction. The original allocation or Vulkan error is propagated.

## Outcomes

**Success.** A copyable `Texture` owns a fixed-size, bound 2D image or cubemap
and an internal default view over its allocated mip chain. Its texels remain
undefined until an upload initializes them. Creation produced no completion
point because it submitted no GPU work.

**Failure.** No public handle is returned; temporary image and allocation
owners are released. Pool caches may change during cleanup or budget reclamation,
but existing live ranges are not evicted.

## Related information

- [UC Allocate a compatible device-memory range](allocate-memory-range.md) explains
  how the image obtains an aligned range from the Engine pool.
- [UC Return a resource memory range](release-memory-range.md) explains destruction
  and range release after the last shared owner is gone.
- [UC Create a buffer](create-buffer.md) shows the corresponding resource-creation
  flow and caller-specific memory intent.
- [UC Upload texture contents or regions](upload-texture.md) explains how a caller
  initializes the image and how uncovered texels remain undefined.
- [Ownership](../design/contracts/resources.md#ownership),
  [allocation, uploads and descriptors](../design/contracts/resources.md#allocation-uploads-and-descriptors)
  and [frame contexts and retirement](../design/contracts/resources.md#frame-contexts-and-retirement)
  define shared lifetime and allocation guarantees.
- Vulkan's [resource creation chapter](https://docs.vulkan.org/spec/latest/chapters/resources.html)
  and [memory-allocation guide](https://docs.vulkan.org/guide/latest/memory_allocation.html)
  describe image creation and device-memory suballocation; the image type, view
  policy and pool behavior above are Panda choices.
