#pragma once

/// @file
/// Engine-owned upload submission and completion operations.

#include <chrono>
#include <panda/Error.hpp>
#include <panda/compute/ComputeManager.hpp>
#include <panda/submission/CompletionPoint.hpp>
#include <panda/submission/UploadBatch.hpp>

namespace panda
{
class Engine;
}

namespace panda::core::vulkan::upload
{
class UploadManager;
}

namespace panda::detail
{
class EngineImpl;
class SubmissionQueue;
}

namespace panda::submission
{
/// @brief Creates upload batches and observes submitted work for one Engine.
/// This facade is borrowed from Engine and must not outlive it. Calls are serialized
/// with other operations on the owning Engine.
class SubmissionManager final
{
public:
    SubmissionManager(const SubmissionManager&) = delete;
    auto operator=(const SubmissionManager&) -> SubmissionManager& = delete;
    SubmissionManager(SubmissionManager&&) = delete;
    auto operator=(SubmissionManager&&) -> SubmissionManager& = delete;
    ~SubmissionManager() = default;

    /// @brief Creates an empty batch borrowing this Engine; may allocate.
    /// @return A valid batch with no writes. Submits no work and performs no completion wait.
    /// Unsubmitted batches must be destroyed before Engine; successful submit consumes the batch.
    [[nodiscard]] auto createUploadBatch() const -> UploadBatch;

    /// @brief Queries GPU completion without waiting; does not indicate display/presentation completion.
    /// @return Completion state or a backend error; empty/foreign tokens are InvalidArgument.
    [[nodiscard]] auto pollCompletion(CompletionPoint point) const -> Result<bool>;

    /// @brief Explicitly waits for GPU work; timeout is in nanoseconds and must be nonnegative.
    /// @return Completed, Timeout, or a backend error; rejects empty/foreign tokens.
    [[nodiscard]] auto waitCompletion(CompletionPoint point, std::chrono::nanoseconds timeout) const
        -> Result<WaitStatus>;

private:
    friend class ::panda::Engine;
    friend class panda::detail::EngineImpl;

    explicit SubmissionManager(panda::detail::SubmissionQueue& submissions,
                               panda::core::vulkan::upload::UploadManager& uploads,
                               compute::ComputeManager& compute) noexcept;

    panda::detail::SubmissionQueue& _submissions;
    panda::core::vulkan::upload::UploadManager& _uploads;
    compute::ComputeManager& _compute;
};
}
