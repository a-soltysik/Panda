# Upload texture contents or regions

## Goal and boundary

An application initializes a newly created `Texture` through an `UploadBatch`.
The flow starts with a live `Engine` and a texture created by that Engine; it
ends when the queue accepts the copies, the unsubmitted batch is cancelled, or
an operation returns an error. Queue acceptance returns a `CompletionPoint`.
The flow covers 2D regions, supplied or generated mip chains, and cubemap faces;
it does not cover texture creation or later editing.

**Panda** validates the image-copy description, reserves the texture for one
batch, snapshots source bytes, records the required image layouts and retains
resources through completion. **The application** supplies the bytes and region
layout, submits the batch and observes completion when needed. Buffer and texture
uploads use the same byte-staging operation; buffer-specific ordering and
ownership are described in [UC Upload bytes into a buffer](upload-buffer.md).

## Preconditions

1. **Engine and texture.** The `Engine` is live, the `Texture` belongs to it,
   and its operations are serialized on the Engine execution thread.
2. **Texture is available for initialization.** It has not already been
   submitted for upload and is not reserved by another unsubmitted batch.

## Main flow

1. **Create a batch.** The application calls `SubmissionManager::createUploadBatch()`.
   The batch borrows the Engine and owns no GPU work until submission; batch
   creation and the shared submission queue are covered by
   [UC Upload bytes into a buffer](upload-buffer.md).
2. **Validate and reserve the texture.** The full-image overload writes a 2D
   base level. The region overload selects a texel rectangle, mip level and
   image layer; cubemap layers identify faces. `UploadManager` checks the Engine,
   usage, format, subresource, region and source layout. The first valid write
   reserves the texture for this batch before staging begins. Further valid
   subresources or 2D single-level regions can be added to the same batch.
3. **Stage each write.** For `SingleLevel`, `Supplied` and `Generate`, Panda
   snapshots source bytes and appends the write only after staging succeeds.
   `Generate` builds the 2D mip chain from its full base image. For
   `GenerateSpecularEnvironment`, Panda retains each full face until all six are
   present, then generates and stages the filtered chain as one addition.
4. **Record and submit the copies.** `UploadManager` builds one `UploadCommand`.
   It transitions copied mip/layer subresources from `UNDEFINED` to
   `TRANSFER_DST_OPTIMAL` before their copies, then transitions them to
   `SHADER_READ_ONLY_OPTIMAL` after the batch's copies. `SubmissionQueue` submits
   the command using the shared Engine timeline; only an accepted queue submit
   commits the texture reservation and returns a `CompletionPoint`. See the
   [UC Commit work to the Engine submission timeline](commit-context-submission.md).

The shared byte-staging path is documented in
[UC Snapshot caller bytes into batch-owned staging](snapshot-upload-staging.md).

```mermaid
sequenceDiagram
    participant A as Application
    participant S as SubmissionManager
    participant B as UploadBatch / Impl
    participant U as UploadManager
    participant T as TextureResource
    participant K as UploadCommand
    participant Q as SubmissionQueue
    participant V as Vulkan
    A->>S: Step 1 - createUploadBatch()
    S->>U: Create batch from the existing upload service
    U-->>S: Batch implementation borrowing Engine
    S-->>A: Batch borrowing Engine
    loop Full mip/layer, cubemap face or 2D single-level region
        A->>B: Step 2 - write(texture, bytes, layout)
        B->>U: Validate texture, usage, subresource, region and source layout
        U-->>B: Validated region and copy layout
        opt First write for this texture in the batch
            B->>T: Reserve texture for batch
            T-->>B: Reservation acquired
        end
        alt GenerateSpecularEnvironment
            B->>B: Step 3 - retain face until all six are present
            B->>B: Generate and stage the full GGX mip chain
        else SingleLevel, Supplied or Generate
            Note over B,U: Step 3 - UC Snapshot caller bytes into batch-owned staging
            B->>B: Append prepared subresources in call order
        end
        B-->>A: Write accepted
    end
    A->>B: Step 4 - submit()
    B->>U: Prepare batch operations
    U->>K: Record image barriers and buffer-to-image copies
    K->>V: Record first-use and sampled-layout transitions around copies
    V-->>K: Command buffer recorded
    U->>Q: Submit packet
    Note over U,Q: Step 4 - UC Commit work to the Engine submission timeline
    Q-)V: Queue work and signal the Engine timeline
    V-->>Q: Submission accepted
    Q-->>U: Committed CompletionPoint
    U-->>B: CompletionPoint
    B->>T: Commit reservation and mark texture uploaded
    B-->>A: CompletionPoint, batch consumed
```

## Notes

**Regions and subresources.** `TextureUploadRegion::offset` is a signed
`glm::ivec2`; `extent` is a `glm::uvec2`. Both are in texels, with x horizontal
and y vertical. `mipLevel` selects the mip, and `arrayLayer` selects the image
layer. Cubemap faces use Vulkan layer order: +X, -X, +Y, -Y, +Z, -Z. The
full-image overload writes the full base level of a 2D texture. Only a 2D
`SingleLevel` texture accepts partial rectangles; mipmapped levels and cubemap
faces must each be supplied in one full-level write. Empty, negative or
out-of-bounds regions are rejected. `rowPitchBytes` is the byte stride between
source pixel rows; zero means tightly packed. A nonzero pitch must fit the copied
row and be a multiple of the pixel size, and the source span must contain every
copied row.

**Mip policies and cubemaps.** `SingleLevel` uploads mip 0; a cubemap needs one
full write for each face. `Supplied` requires every mip of every image layer in
the batch. `Generate` accepts one full base image for a 2D RGBA8/BGRA8 UNORM or
sRGB texture and creates its 2D mip chain. `GenerateSpecularEnvironment` accepts
six full mip-0 faces of a square `Rgba16Float` cubemap and generates its GGX
roughness chain. A submitted supplied chain or cubemap cannot omit a required
level or face.

**Supported images.** Uploads require both transfer-destination and sampled
usage. The public formats are `Rgba8Unorm`, `Rgba8Srgb`, `Bgra8Unorm`,
`Bgra8Srgb` and `Rgba16Float`; cubemaps require `Rgba16Float`. The format's
optimal-tiling transfer and sampled support is checked when the texture is
created.

**Reservation and immutability.** One unsubmitted batch reserves a texture and
may add multiple regions. Destroying that batch before submission releases the
reservation. After a successful queue submit, the texture is marked uploaded and
cannot be written again; publish a replacement texture to edit sampled contents.
If a later region's staging fails, earlier accepted regions and their reservation
remain in the batch.

**Layout and contents.** The image is new and begins in `UNDEFINED`. Panda
transitions copied subresources to transfer-destination layout around their
copies, then makes transfer writes visible to shader reads. Texels outside an
uploaded 2D single-level region remain undefined. A successful submit means the
queue accepted these commands, not that the GPU has finished them. Engine
retains the command, staging pages and destination until completion; see
[UC Reclaim completed upload packets](reclaim-completed-uploads.md) and
[UC Observe or wait for submitted GPU work](observe-completion.md).

## Variants and errors

|                    | Point and condition                                                                                                                                         | Response                                                                                                                    | Resulting state and next action                                                                                                                                                       |
|--------------------|-------------------------------------------------------------------------------------------------------------------------------------------------------------|-----------------------------------------------------------------------------------------------------------------------------|---------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------|
| **Variant&nbsp;1** | Before Step 4: the application destroys the unsubmitted batch                                                                                               | Cancel its queued writes and release staging pages and texture reservations without submitting GPU work                     | The texture can be reserved by a later batch; see [UC Snapshot caller bytes into batch-owned staging](snapshot-upload-staging.md) for page ownership                                  |
| **Error&nbsp;1**   | Step 2: the texture is empty or foreign, usage lacks transfer-destination or sampled, the format is unsupported, or the subresource/region/pitch/source size is invalid | Return `InvalidArgument` or `Unsupported` before reserving the texture or staging this write | Earlier batch operations remain; correct the request and retry |
| **Error&nbsp;2**   | Step 2: another batch reserved the texture, it was already uploaded, or a mipmapped/cubemap write repeats a mip/layer | Reject the write | No write is appended; choose an unwritten mip/layer, use another 2D single-level region, cancel the other batch, or create a replacement after upload |
| **Error&nbsp;3**   | Step 3: collection, staging allocation, mapped copy or cache flush fails                                                                                    | Return the error and do not append this region; see [first-region staging cleanup](#error-3---first-region-staging-failure) | If this was the first region, release its reservation; if earlier regions were accepted, keep their reservation and writes                                                            |
| **Error&nbsp;4**   | Step 4: packet preparation or queue submission fails                                                                                                        | Return the error without a completion point; the batch retains its queued regions and reservation for a permitted retry     | Recoverable failures can be retried with the same batch; device loss does not promise recovery. See [UC Commit work to the Engine submission timeline](commit-context-submission.md) |
| **Error&nbsp;5**   | Step 4: the batch contains no accepted writes                                                                                                               | Return `InvalidArgument`                                                                                                    | The batch remains valid; add a valid write or destroy it                                                                                                                              |
| **Error&nbsp;6**   | Step 4: a supplied chain or cubemap is missing a required mip level or face                                                                                | Return `InvalidArgument` without submitting                                                                                | Accepted writes remain in the batch; add each missing full level/face and retry, or destroy the batch                                                                                |

### Error 3 - First-region staging failure

Entry state: validation succeeded and the first region reserved the texture for
this batch, but no operation for that region has been appended.

```mermaid
sequenceDiagram
    participant B as UploadBatch / Impl
    participant S as UC Snapshot caller bytes into batch-owned staging
    participant T as TextureResource
    participant A as Application
    B->>S: Step 3 - snapshot validated region bytes
    S-->>B: Staging error
    B->>T: Release this batch's first-region reservation
    T-->>B: Texture unreserved
    B-->>A: Return write error, region not queued
```

If a later region fails, the first accepted region still owns the reservation;
the failed later region is omitted while earlier writes remain available for
submission or cancellation.

## Outcomes

**Submitted.** The Engine queue accepted the batch and returned a
`CompletionPoint`. The public batch is consumed, the texture is immutable, and
the application may use the point to observe queue completion. The point does
not itself retain the Engine or texture.

**Cancelled or failed before submission.** No completion point is issued. An
unsubmitted batch can be destroyed to release its staging pages and reservations;
a failed submission keeps the batch available for a retry permitted by the
returned error. An incomplete supplied chain or cubemap can accept its missing
full-level writes before submission is retried.

## Related information

- [UC Create a texture and its default view](create-texture.md) explains texture
  creation, its default view and undefined initial contents.
- [UC Upload bytes into a buffer](upload-buffer.md) shows the shared batch and
  submission path; [UC Snapshot caller bytes into batch-owned staging](snapshot-upload-staging.md)
  documents the common byte-staging operation.
- [UC Commit work to the Engine submission timeline](commit-context-submission.md)
  explains queue acceptance and timeline publication.
- [UC Reclaim completed upload packets](reclaim-completed-uploads.md) explains how
  submitted packets retain and release texture and staging owners.
- [UC Observe or wait for submitted GPU work](observe-completion.md) explains the
  returned completion token.
- The [rendering contract](../design/contracts/rendering.md#built-in-materials)
  defines supported texture mip policies and environment-map requirements.
- [Allocation, uploads and resource lifetimes](../development/tasks/resource-lifetimes.md)
  records the accepted implementation scope and evidence.
- [`vkCmdCopyBufferToImage`](https://docs.vulkan.org/refpages/latest/refpages/source/vkCmdCopyBufferToImage.html)
  specifies the Vulkan command used for each texture region.
- [Vulkan synchronization examples](https://docs.vulkan.org/guide/latest/synchronization_examples.html)
  explain image transfer and shader-read layout dependencies.
