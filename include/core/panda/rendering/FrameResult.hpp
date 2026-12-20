#pragma once

/// @file
/// Result of one rendering operation and its presentation request.

#include <cstdint>
#include <optional>
#include <panda/Error.hpp>
#include <panda/rendering/SampleCount.hpp>  // IWYU pragma: export
#include <panda/submission/CompletionPoint.hpp>

namespace panda::rendering
{
/// @brief GPU work accepted for one frame and its effective rendering settings.
struct FrameSubmission
{
    /// @brief Engine-scoped token for the accepted GPU work.
    submission::CompletionPoint completion;
    /// @brief Color/depth sample count used by this submission.
    SampleCount effectiveSampleCount {SampleCount::One};
    /// @brief Effective anisotropy limit for trilinear mipmapped material samplers.
    float effectiveAnisotropyLimit {1.0F};
};

/// @brief Outcome of requesting presentation for a submitted frame.
enum class PresentationStatus : std::uint8_t
{
    /// The frame was rendered without a window presentation request.
    NotApplicable,
    /// The backend accepted the presentation request.
    Presented,
    /// No image was available for this frame.
    Skipped,
    /// The window had no usable framebuffer extent.
    Suspended,
    /// Swapchain recreation is pending.
    RecreatePending,
};

/// @brief Submission and presentation outcome for one rendering operation.
struct FrameResult
{
    /// @brief Submitted GPU work, absent when this call did not submit a frame.
    std::optional<FrameSubmission> submission {};
    /// @brief Presentation outcome, or the presentation error after a successful submission.
    Result<PresentationStatus> presentation {PresentationStatus::NotApplicable};
};
}
