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
auto Stopwatch::getElapsed() const -> Duration
{
    return panda::test::ScopedMock<panda::test::StopwatchMock>::getActiveMock().getElapsed();
}

// cppcheck-suppress functionStatic
auto Stopwatch::getElapsedSeconds() const -> float
{
    return panda::test::ScopedMock<panda::test::StopwatchMock>::getActiveMock().getElapsedSeconds();
}

// cppcheck-suppress functionStatic
auto Stopwatch::takeDeltaSeconds() -> float
{
    return panda::test::ScopedMock<panda::test::StopwatchMock>::getActiveMock().takeDeltaSeconds();
}

// NOLINTEND(readability-convert-member-functions-to-static)
}
