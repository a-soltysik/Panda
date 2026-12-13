#include <panda/Stopwatch.hpp>

#include "ScopedMock.hpp"
#include "panda/core/StopwatchMock.hpp"

namespace panda
{
// Link-time replacements must keep the production member signatures.
// NOLINTBEGIN(readability-convert-member-functions-to-static)
// cppcheck-suppress functionStatic
void Stopwatch::start()
{
    panda::test::ScopedMock<panda::test::StopwatchMock>::getActiveMock().start();
}

// cppcheck-suppress functionStatic
auto Stopwatch::elapsed() const -> Duration
{
    return panda::test::ScopedMock<panda::test::StopwatchMock>::getActiveMock().elapsed();
}

// cppcheck-suppress functionStatic
auto Stopwatch::elapsedSeconds() const -> float
{
    return panda::test::ScopedMock<panda::test::StopwatchMock>::getActiveMock().elapsedSeconds();
}

// cppcheck-suppress functionStatic
auto Stopwatch::deltaSeconds() -> float
{
    return panda::test::ScopedMock<panda::test::StopwatchMock>::getActiveMock().deltaSeconds();
}

// NOLINTEND(readability-convert-member-functions-to-static)
}
