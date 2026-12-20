#pragma once

/// @file
/// Deferred commands for one application-driven Vulkan compute submission.

#include <cstddef>
#include <cstdint>
#include <memory>
#include <panda/Error.hpp>
#include <panda/submission/CompletionPoint.hpp>
#include <span>

namespace panda::detail
{
class ComputeBatchImpl;
}

namespace panda::compute
{
class ComputeManager;

/// @brief Move-only compute commands borrowing their Engine until submitted or destroyed.
/// Destruction before a successful submit discards CPU commands without GPU work.
class ComputeBatch final
{
public:
    ComputeBatch(const ComputeBatch&) = delete;
    auto operator=(const ComputeBatch&) -> ComputeBatch& = delete;
    /// @brief Transfers the pending commands and Engine borrow.
    /// @param other Batch to transfer from.
    ComputeBatch(ComputeBatch&& other) noexcept;
    /// @brief Discards this batch's pending commands and takes the source batch.
    /// @param other Batch to transfer from.
    auto operator=(ComputeBatch&& other) noexcept -> ComputeBatch&;
    ~ComputeBatch();

    /// @brief Copies push-constant bytes for subsequent dispatches.
    /// @return Success or InvalidArgument when the bytes do not match the program.
    [[nodiscard]] auto setPushConstants(std::span<const std::byte> bytes) -> Result<void>;

    /// @brief Records one dispatch using application-selected workgroup counts.
    /// @return Success or a validation/device-limit error.
    [[nodiscard]] auto dispatch(std::uint32_t x, std::uint32_t y, std::uint32_t z) -> Result<void>;

    /// @brief Records and submits this batch without waiting for completion.
    /// @return A completion point on success. A batch without dispatches is InvalidArgument.
    /// Failure before queue submission leaves the batch and its commands available for retry.
    /// Success consumes the batch; destroying an unsubmitted batch submits no work.
    [[nodiscard]] auto submit() -> Result<submission::CompletionPoint>;

private:
    friend class ComputeManager;
    explicit ComputeBatch(std::unique_ptr<panda::detail::ComputeBatchImpl> implementation);

    std::unique_ptr<panda::detail::ComputeBatchImpl> _implementation;
};
}
