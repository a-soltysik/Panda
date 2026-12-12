#pragma once

/// @file
/// Explicit fixed-step scheduling for application-driven CPU physics.

#include <cstddef>
#include <functional>
#include <panda/base/Error.hpp>

namespace panda::physics
{
/// @brief Accumulates elapsed seconds and invokes a simulation step at a fixed rate.
class FixedStepAccumulator final
{
public:
    /// Maximum callback invocations from one call to advance.
    static constexpr auto defaultMaximumStepsPerUpdate = std::size_t {5};

    /// A callback that performs exactly one step using the configured interval.
    using StepCallback = std::function<Result<void>()>;

    /// @brief Creates a scheduler for the PhysicsWorld's configured fixed interval.
    /// @param fixedTimeStepSeconds Positive finite interval; keep it equal to the world's step.
    /// @param maximumStepsPerUpdate Work limit per update. Remaining time is kept, not dropped.
    /// @return InvalidArgument for a nonpositive interval or zero maximum step count.
    [[nodiscard]] static auto create(float fixedTimeStepSeconds,
                                     std::size_t maximumStepsPerUpdate = defaultMaximumStepsPerUpdate)
        -> Result<FixedStepAccumulator>;

    /// @brief Runs due steps, up to the configured per-update maximum.
    /// @param elapsedSeconds Finite nonnegative time since the previous update, in seconds.
    /// @param step Runs one physics tick; an error leaves that tick and later time accumulated.
    /// @return Number of completed steps, or InvalidArgument for invalid elapsed time or callback.
    [[nodiscard]] auto advance(float elapsedSeconds, const StepCallback& step) -> Result<std::size_t>;

    /// @brief Returns the configured interval; recreate the accumulator if the world's interval changes.
    [[nodiscard]] auto getFixedTimeStep() const noexcept -> float;

private:
    explicit FixedStepAccumulator(float fixedTimeStepSeconds);

    float _fixedTimeStepSeconds {};
    std::size_t _maximumStepsPerUpdate {defaultMaximumStepsPerUpdate};
    double _accumulatedSeconds {};
};
}
