#pragma once

/// @file
/// Opaque completion of work submitted by one Engine.

#include <cstdint>

namespace panda::detail
{
class SubmissionQueue;
}

namespace panda::submission
{
/// @brief Copyable completion token; does not retain its Engine or any resource.
/// A default token represents no submitted work. Engine outlives all uses of a
/// token. Values are issued only after successful submission and survive moves of their Engine owner.
class CompletionPoint final
{
public:
    /// @brief Creates an empty token; poll/wait reject empty tokens.
    CompletionPoint();
    /// @brief Reports whether this token identifies submitted work.
    [[nodiscard]] auto isValid() const noexcept -> bool;

private:
    friend class panda::detail::SubmissionQueue;
    std::uint64_t _contextId {0};
    std::uint64_t _value {0};
};

/// @brief Outcome of an explicit completion wait; timeout is not completion.
enum class WaitStatus : std::uint8_t
{
    /// All Vulkan work protected by the token completed.
    Completed,
    /// The deadline expired; submitted work may still be pending.
    Timeout
};
}
