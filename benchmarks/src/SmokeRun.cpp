#include "SmokeRun.hpp"

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <exception>
#include <expected>
#include <format>
#include <iterator>
#include <panda/rendering/PerformanceManager.hpp>
#include <print>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "SmokeRunBackend.hpp"
#include "panda_bench/Arguments.hpp"
#include "panda_bench/Report.hpp"

namespace panda_bench
{
namespace
{
auto runFailure(std::string message) -> Failure
{
    return {.message = std::move(message)};
}

auto invalidRun(std::string message) -> Failure
{
    return {.outcome = "invalid", .message = std::move(message)};
}

auto statusName(FrameStatus status) -> std::string_view
{
    switch (status)
    {
    case FrameStatus::Presented:
        return "presented";
    case FrameStatus::Skipped:
        return "skipped";
    case FrameStatus::Suspended:
        return "suspended";
    case FrameStatus::RecreatePending:
        return "recreate pending";
    }
    return "unknown";
}
}

SmokeRun::SmokeRun(SmokeRunContext context)
    : _options {context.options},
      _report {context.report},
      _run {context.run},
      _backend {context.backend},
      _stopwatch {context.stopwatch}
{
}

auto SmokeRun::execute() -> std::expected<void, Failure>
{
    auto execution = executeSafely();
    _stopwatch.start();
    _backend.teardown();
    _run.teardownDuration = _stopwatch.getElapsedAs<std::chrono::nanoseconds>();
    return execution;
}

auto SmokeRun::executeSafely() -> std::expected<void, Failure>
{
    try
    {
        return executeRun();
    }
    catch (const std::exception& error)
    {
        return std::unexpected {runFailure(error.what())};
    }
    catch (...)
    {
        return std::unexpected {runFailure("Unexpected benchmark failure")};
    }
}

auto SmokeRun::executeRun() -> std::expected<void, Failure>
{
    if (const auto initialized = initializeTimed(); !initialized)
    {
        return initialized;
    }
    auto phases = executePhases();
    _run.effectiveSampleCount = _backend.effectiveSampleCount();
    _run.effectiveAnisotropy = _backend.effectiveAnisotropy();
    return phases;
}

auto SmokeRun::initializeTimed() -> std::expected<void, Failure>
{
    _stopwatch.start();
    try
    {
        auto result = initialize();
        _run.startupDuration = _stopwatch.getElapsedAs<std::chrono::nanoseconds>();
        return result;
    }
    catch (...)
    {
        _run.startupDuration = _stopwatch.getElapsedAs<std::chrono::nanoseconds>();
        throw;
    }
}

auto SmokeRun::initialize() -> std::expected<void, Failure>
{
    const auto environment = _backend.initialize(_options);
    if (!environment)
    {
        return std::unexpected {environment.error()};
    }
    const auto extent = environment->framebufferExtent;
    if (extent.x == 0 || extent.y == 0)
    {
        return std::unexpected {invalidRun("The benchmark window is minimized")};
    }
    if (_options.profile == "reference-1080p-v1" && extent != glm::uvec2 {1920, 1080})
    {
        return std::unexpected {invalidRun("The reference profile requires a 1920x1080 framebuffer")};
    }
    _initialExtent = extent;
    _run.framebufferWidth = extent.x;
    _run.framebufferHeight = extent.y;
    _run.effectivePresentationMode = environment->presentationMode;
    _report.gpuModel = environment->gpuModel;
    _report.driver = environment->driver;
    _report.vulkanApiVersion = environment->vulkanApiVersion;
    return {};
}

auto SmokeRun::executePhases() -> std::expected<void, Failure>
{
    std::println("Run {}: warmup ({} s)", _run.runIndex, _options.warmupDuration.count());
    if (const auto warmup = executePhase(_options.warmupDuration, false); !warmup)
    {
        return warmup;
    }
    std::println("Run {}: measuring ({} s)", _run.runIndex, _options.measurementDuration.count());
    if (const auto measurement = executePhase(_options.measurementDuration, true); !measurement)
    {
        return measurement;
    }
    return finishMeasurement();
}

auto SmokeRun::executePhase(std::chrono::seconds duration, bool measuring) -> std::expected<void, Failure>
{
    if (duration.count() == 0)
    {
        return {};
    }
    _stopwatch.start();
    if (measuring)
    {
        _firstMeasurementFrame = _submittedFrameCount;
    }
    while (_stopwatch.getElapsed() < duration)
    {
        if (const auto iteration = executeIteration(measuring); !iteration)
        {
            return iteration;
        }
    }
    recordPhaseDuration(measuring);
    return {};
}

void SmokeRun::recordPhaseDuration(bool measuring)
{
    const auto duration = _stopwatch.getElapsedAs<std::chrono::nanoseconds>();
    if (measuring)
    {
        _run.measurementWallDuration = duration;
        _measurementEndFrame = _submittedFrameCount;
    }
    else
    {
        _run.warmupDuration = duration;
    }
}

auto SmokeRun::executeIteration(bool measuring) -> std::expected<void, Failure>
{
    if (const auto ready = verifyWindowState(); !ready)
    {
        return ready;
    }
    if (const auto submitted = submitFrame(measuring); !submitted)
    {
        return submitted;
    }
    if (const auto samples = collectAvailableSamples(measuring, _submittedFrameCount); !samples)
    {
        return samples;
    }
    return processWindowEvents();
}

auto SmokeRun::verifyWindowState() -> std::expected<void, Failure>
{
    if (_backend.shouldClose())
    {
        return std::unexpected {invalidRun("The benchmark window was closed before the run completed")};
    }
    return checkExtent();
}

auto SmokeRun::checkExtent() -> std::expected<void, Failure>
{
    const auto extent = _backend.getFramebufferExtent();
    if (!extent)
    {
        return std::unexpected {extent.error()};
    }
    if (extent->x == 0 || extent->y == 0)
    {
        return std::unexpected {invalidRun("The benchmark window became minimized")};
    }
    if (extent->x != _initialExtent.x || extent->y != _initialExtent.y)
    {
        return std::unexpected {invalidRun("The framebuffer extent changed during the run")};
    }
    return {};
}

auto SmokeRun::submitFrame(bool measuring) -> std::expected<void, Failure>
{
    const auto frame = _backend.submitFrame();
    if (!frame)
    {
        return std::unexpected {frame.error()};
    }
    if (*frame != FrameStatus::Presented)
    {
        return std::unexpected {
            invalidRun(std::format("The frame was {} during the controlled run", statusName(*frame)))};
    }
    ++_submittedFrameCount;
    _hasSubmittedFrame = true;
    if (measuring)
    {
        ++_run.measurementSubmittedFrames;
    }
    else
    {
        ++_run.warmupSubmittedFrames;
    }
    return {};
}

auto SmokeRun::collectAvailableSamples(bool measuring, std::uint64_t endFrame) -> std::expected<void, Failure>
{
    const auto samples = _backend.takeAvailableSamples();
    if (!samples)
    {
        return std::unexpected {samples.error()};
    }
    if (measuring)
    {
        appendMeasurementSamples(*samples, endFrame);
    }
    return {};
}

void SmokeRun::appendMeasurementSamples(const std::vector<panda::rendering::FramePerformanceSample>& samples,
                                        std::uint64_t endFrame)
{
    std::ranges::copy_if(samples, std::back_inserter(_run.frameSamples), [this, endFrame](const auto& sample) {
        return sample.frameIndex >= _firstMeasurementFrame && sample.frameIndex < endFrame;
    });
}

auto SmokeRun::processWindowEvents() -> std::expected<void, Failure>
{
    const auto input = _backend.processInput();
    if (!input)
    {
        return std::unexpected {input.error()};
    }
    return checkExtent();
}

auto SmokeRun::finishMeasurement() -> std::expected<void, Failure>
{
    if (!_hasSubmittedFrame)
    {
        return std::unexpected {invalidRun("No frame was submitted during the run")};
    }
    if (const auto waited = waitForLastFrame(); !waited)
    {
        return waited;
    }
    return drainSamples();
}

auto SmokeRun::waitForLastFrame() -> std::expected<void, Failure>
{
    _stopwatch.start();
    const auto waited = _backend.waitForLastFrame(std::chrono::seconds {30});
    _run.completionWaitDuration = _stopwatch.getElapsedAs<std::chrono::nanoseconds>();
    return waited;
}

auto SmokeRun::drainSamples() -> std::expected<void, Failure>
{
    _stopwatch.start();
    const auto remaining = _backend.takeAvailableSamples();
    _run.sampleDrainDuration = _stopwatch.getElapsedAs<std::chrono::nanoseconds>();
    if (!remaining)
    {
        return std::unexpected {remaining.error()};
    }
    appendMeasurementSamples(*remaining, _measurementEndFrame);
    std::ranges::sort(_run.frameSamples, {}, &panda::rendering::FramePerformanceSample::frameIndex);
    return verifySampleCount();
}

auto SmokeRun::verifySampleCount() const -> std::expected<void, Failure>
{
    if (_run.frameSamples.size() != _run.measurementSubmittedFrames)
    {
        return std::unexpected {invalidRun(std::format("Expected {} frame samples but got {}",
                                                       _run.measurementSubmittedFrames,
                                                       _run.frameSamples.size()))};
    }
    return {};
}
}
