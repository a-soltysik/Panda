#pragma once

/// @file
/// A clock-backed interval timer.

#include <chrono>

namespace panda
{
/// @brief Measures time intervals using the steady clock.
class Stopwatch
{
public:
    /// @brief Steady-clock time point used to start the stopwatch.
    using TimePoint = std::chrono::steady_clock::time_point;

    /// @brief Elapsed duration measured by the steady clock.
    using Duration = std::chrono::steady_clock::duration;

    /// @brief Starts a new interval at the current clock value.
    void start();

    /// @brief Returns the time since the last start or delta measurement without resetting it.
    [[nodiscard]] auto getElapsed() const -> Duration;

    /// @brief Returns the elapsed interval converted to the requested chrono duration.
    template <typename TargetDuration>
    [[nodiscard]] auto getElapsedAs() const -> TargetDuration
    {
        return std::chrono::duration_cast<TargetDuration>(getElapsed());
    }

    /// @brief Returns the time since the last start or delta measurement in seconds.
    [[nodiscard]] auto getElapsedSeconds() const -> float;

    /// @brief Returns seconds since the last start or delta measurement and begins a new interval.
    /// Call start before the first measurement.
    [[nodiscard]] auto takeDeltaSeconds() -> float;

private:
    TimePoint _start;
};
}
