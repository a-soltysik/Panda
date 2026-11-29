#pragma once

#include <chrono>

namespace panda_bench::utils
{
template <typename Clock>
class Stopwatch
{
public:
    using TimePoint = Clock::time_point;
    using Duration = Clock::duration;

    Stopwatch() = default;
    Stopwatch(const Stopwatch&) = default;
    Stopwatch(Stopwatch&&) = default;
    virtual ~Stopwatch() = default;

    auto operator=(const Stopwatch&) -> Stopwatch& = default;
    auto operator=(Stopwatch&&) -> Stopwatch& = default;

    [[nodiscard]] virtual auto now() const -> TimePoint
    {
        return Clock::now();
    }

    void start()
    {
        _start = now();
    }

    [[nodiscard]] auto elapsed() const -> Duration
    {
        return now() - _start;
    }

private:
    TimePoint _start {};
};
}
