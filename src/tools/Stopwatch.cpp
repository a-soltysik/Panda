#include <chrono>
#include <panda/tools/Stopwatch.hpp>

namespace panda::tools
{
void Stopwatch::start()
{
    _start = std::chrono::steady_clock::now();
}

auto Stopwatch::elapsed() const -> Duration
{
    return std::chrono::steady_clock::now() - _start;
}

auto Stopwatch::elapsedSeconds() const -> float
{
    return std::chrono::duration<float> {elapsed()}.count();
}

auto Stopwatch::deltaSeconds() -> float
{
    const auto current = std::chrono::steady_clock::now();
    const auto duration = std::chrono::duration<float> {current - _start}.count();
    _start = current;
    return duration;
}
}
