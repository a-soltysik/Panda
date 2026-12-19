#include <chrono>
#include <panda/Stopwatch.hpp>

namespace panda
{
void Stopwatch::start()
{
    _start = std::chrono::steady_clock::now();
}

auto Stopwatch::getElapsed() const -> Duration
{
    return std::chrono::steady_clock::now() - _start;
}

auto Stopwatch::getElapsedSeconds() const -> float
{
    return getElapsedAs<std::chrono::duration<float>>().count();
}

auto Stopwatch::takeDeltaSeconds() -> float
{
    const auto current = std::chrono::steady_clock::now();
    const auto duration = std::chrono::duration<float> {current - _start}.count();
    _start = current;
    return duration;
}
}
