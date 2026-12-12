#include <cmath>
#include <cstddef>
#include <expected>
#include <panda/base/Error.hpp>
#include <panda/physics/FixedStepAccumulator.hpp>

namespace panda::physics
{
FixedStepAccumulator::FixedStepAccumulator(float fixedTimeStepSeconds)
    : _fixedTimeStepSeconds {fixedTimeStepSeconds}
{
}

auto FixedStepAccumulator::create(float fixedTimeStepSeconds, std::size_t maximumStepsPerUpdate)
    -> Result<FixedStepAccumulator>
{
    if (!std::isfinite(fixedTimeStepSeconds) || fixedTimeStepSeconds <= 0.0F || maximumStepsPerUpdate == 0)
    {
        return std::unexpected(makeError(ErrorCode::InvalidArgument,
                                         "Fixed-step interval must be positive and the update limit must be nonzero"));
    }
    auto accumulator = FixedStepAccumulator {fixedTimeStepSeconds};
    accumulator._maximumStepsPerUpdate = maximumStepsPerUpdate;
    return accumulator;
}

auto FixedStepAccumulator::advance(float elapsedSeconds, const StepCallback& step) -> Result<std::size_t>
{
    const auto elapsed = static_cast<double>(elapsedSeconds);
    if (!std::isfinite(elapsedSeconds) || elapsedSeconds < 0.0F || !step ||
        !std::isfinite(_accumulatedSeconds + elapsed))
    {
        return std::unexpected(
            makeError(ErrorCode::InvalidArgument,
                      "Elapsed time must be finite and nonnegative and the step callback must exist"));
    }
    _accumulatedSeconds += elapsed;
    auto completedSteps = std::size_t {};
    const auto fixedTimeStep = static_cast<double>(_fixedTimeStepSeconds);
    while (_accumulatedSeconds >= fixedTimeStep && completedSteps < _maximumStepsPerUpdate)
    {
        if (auto result = step(); !result)
        {
            return std::unexpected(result.error());
        }
        _accumulatedSeconds -= fixedTimeStep;
        ++completedSteps;
    }
    return completedSteps;
}

auto FixedStepAccumulator::getFixedTimeStep() const noexcept -> float
{
    return _fixedTimeStepSeconds;
}
}
