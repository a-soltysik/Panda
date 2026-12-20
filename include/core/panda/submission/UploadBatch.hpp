#pragma once

/// @file
/// Owned staging for asynchronous buffer uploads.

#include <cstddef>
#include <cstdint>
#include <glm/vec2.hpp>
#include <memory>
#include <panda/Error.hpp>
#include <panda/resources/Buffer.hpp>
#include <panda/resources/Mesh.hpp>
#include <panda/resources/Texture.hpp>
#include <panda/submission/CompletionPoint.hpp>
#include <span>

namespace panda
{
}

namespace panda::geometry
{
struct Geometry;
}

namespace panda::detail
{
class UploadBatchImpl;
}

namespace panda::submission
{
class SubmissionManager;

/// @brief Destination mip level, texel rectangle and source row layout for a texture upload.
struct TextureUploadRegion
{
    /// Nonnegative destination offset in texels (x is horizontal, y is vertical);
    /// must fit within the selected mip.
    glm::ivec2 offsetTexels {};
    /// Nonempty extent in texels (x is width, y is height); must fit within the
    /// selected mip.
    glm::uvec2 extent;
    /// Destination mip level; supplied chains require every level on every image layer.
    std::uint32_t mipLevel {0};
    /// Byte stride between source pixel rows; zero means tightly packed rows.
    std::uint64_t sourceRowStrideBytes {0};
    /// Destination image layer (2D textures use zero); cubemap faces use Vulkan
    /// order: +X, -X, +Y, -Y, +Z, -Z.
    std::uint32_t arrayLayer {0};
};

/// @brief Move-only batch borrowing its Engine until submitted or destroyed.
/// Calls and destruction are serialized with Engine. Moving Engine preserves
/// the batch. Destruction before submit cancels its writes without GPU work.
class UploadBatch final
{
public:
    /// @brief Creates an empty handle; only isValid() is safe until it owns a batch.
    UploadBatch();
    UploadBatch(const UploadBatch&) = delete;
    auto operator=(const UploadBatch&) -> UploadBatch& = delete;
    /// @brief Transfers the batch and leaves other empty.
    UploadBatch(UploadBatch&& other) noexcept;
    /// @brief Cancels this unsubmitted batch and transfers other's batch.
    auto operator=(UploadBatch&& other) noexcept -> UploadBatch&;
    /// @brief Releases unsubmitted staging and retained destinations; does not wait.
    ~UploadBatch();
    /// @brief Reports whether this object owns a batch; the only operation safe after a move.
    [[nodiscard]] auto isValid() const noexcept -> bool;
    /// @brief Copies bytes into owned staging before returning; may allocate.
    /// @param destination Buffer from the same Engine with transfer-destination usage.
    /// @param offsetBytes Destination offset in bytes.
    /// @param bytes Nonempty caller data; its lifetime may end after this call.
    /// @return Success or a validation/allocation/cache error. Failed writes leave earlier writes intact.
    /// Writes are applied in insertion order, including overlapping destination ranges.
    [[nodiscard]] auto write(const resources::Buffer& destination,
                             std::uint64_t offsetBytes,
                             std::span<const std::byte> bytes) -> Result<void>;
    /// @brief Snapshots a mesh's complete vertex and optional index data into owned staging.
    /// @param destination Mesh from the same Engine.
    /// @param vertexBytes Exactly vertexCount * vertexStrideBytes bytes.
    /// @param indexBytes Exactly the declared index storage size, or empty for a non-indexed mesh.
    /// @return Success or a validation/allocation/cache error. Failure queues no part of this mesh write;
    /// earlier writes in the batch remain intact.
    [[nodiscard]] auto write(const resources::Mesh& destination,
                             std::span<const std::byte> vertexBytes,
                             std::span<const std::byte> indexBytes = {}) -> Result<void>;
    /// @brief Snapshots standard CPU geometry into a matching Mesh.
    /// @param destination Mesh with the standard geometry vertex layout and matching index type.
    /// @param geometry CPU geometry whose lifetime may end after this call.
    /// Indices must refer to supplied vertices; validation examines each index once.
    /// @return Success or a validation/allocation/cache error; failure queues no part of this mesh write.
    [[nodiscard]] auto write(const resources::Mesh& destination, const geometry::Geometry& geometry) -> Result<void>;
    /// @brief Snapshots a full base-level 2D texture upload into owned staging.
    /// @param destination 2D texture from the same Engine with transfer-destination and sampled usage.
    /// @param bytes Source texels in a supported PixelFormat, with rows separated by sourceRowStrideBytes.
    /// @param sourceRowStrideBytes Source byte stride between pixel rows; zero means tightly packed.
    /// @return Success or a validation/allocation/cache error. Failed writes leave earlier writes intact.
    /// Generate policy uploads derive the full chain from this base level. Supplied policy uploads this as level zero;
    /// add the remaining full levels with the region overload before submitting. Use the region overload for
    /// cubemaps. A texture can be uploaded only once.
    [[nodiscard]] auto write(const resources::Texture& destination,
                             std::span<const std::byte> bytes,
                             std::uint64_t sourceRowStrideBytes = 0) -> Result<void>;
    /// @brief Snapshots one texture region or full mip level into owned staging.
    /// @param destination Texture from the same Engine with transfer-destination and sampled usage.
    /// @param bytes Source begins at the first copied texel; each row uses sourceRowStrideBytes.
    /// @param region Destination rectangle, mip level, array layer and source row stride in bytes. Cubemap writes
    /// require a full face. Supplied cubemaps need every face and mip; GenerateSpecularEnvironment needs six base
    /// faces and generates the roughness mips internally. Supplied 2D chains need every level before submission.
    /// @return Success or a validation/allocation/cache error. Failed writes leave earlier writes intact.
    /// Multiple calls for one texture must use the same batch; regions are copied in insertion order.
    [[nodiscard]] auto write(const resources::Texture& destination,
                             std::span<const std::byte> bytes,
                             const TextureUploadRegion& region) -> Result<void>;
    /// @brief Submits all writes on Engine's graphics/compute queue without waiting for completion.
    /// @return A committed point or a preparation/submission error; a valid batch with no writes is InvalidArgument.
    /// Success consumes this handle. Engine retains command resources, staging and
    /// destinations until completion. Recoverable failure leaves the batch available to retry.
    [[nodiscard]] auto submit() -> Result<CompletionPoint>;

private:
    friend class SubmissionManager;
    explicit UploadBatch(std::unique_ptr<panda::detail::UploadBatchImpl> impl);
    std::unique_ptr<panda::detail::UploadBatchImpl> _impl;
};
}
