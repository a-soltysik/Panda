#pragma once

#include <gmock/gmock.h>

#include <panda/tools/Stopwatch.hpp>

namespace panda::test
{
// GMock's generated declarations use its required return-type-first syntax.
// NOLINTBEGIN(modernize-use-trailing-return-type)
class StopwatchMock
{
public:
    MOCK_METHOD(void, start, (), ());
    MOCK_METHOD(panda::tools::Stopwatch::Duration, elapsed, (), (const));
    MOCK_METHOD(float, elapsedSeconds, (), (const));
    MOCK_METHOD(float, deltaSeconds, (), ());
};

// NOLINTEND(modernize-use-trailing-return-type)
}
