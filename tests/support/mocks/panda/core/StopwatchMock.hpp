#pragma once

#include <gmock/gmock.h>

#include <panda/Stopwatch.hpp>

namespace panda::test
{
// GMock's generated declarations use its required return-type-first syntax.
// NOLINTBEGIN(modernize-use-trailing-return-type)
class StopwatchMock
{
public:
    MOCK_METHOD(void, start, (), ());
    MOCK_METHOD(panda::Stopwatch::Duration, getElapsed, (), (const));
    MOCK_METHOD(float, getElapsedSeconds, (), (const));
    MOCK_METHOD(float, takeDeltaSeconds, (), ());
};

// NOLINTEND(modernize-use-trailing-return-type)
}
