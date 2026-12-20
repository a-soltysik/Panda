#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <panda/rendering/PerformanceManager.hpp>
#include <panda_bench/Statistics.hpp>
#include <span>
#include <vector>

namespace panda_bench
{
namespace
{
constexpr auto medianPercentile = 0.50;
constexpr auto ninetyFifthPercentile = 0.95;
constexpr auto ninetyNinthPercentile = 0.99;

auto nearestRank(const std::vector<std::chrono::nanoseconds>& sorted, double quantile) -> std::chrono::nanoseconds
{
    const auto rank = static_cast<std::size_t>(std::ceil(quantile * static_cast<double>(sorted.size())));
    return sorted.at(std::max(std::size_t {1}, rank) - 1);
}

auto summarizeDurations(std::span<const panda::rendering::FramePerformanceSample> samples,
                        std::chrono::nanoseconds panda::rendering::FramePerformanceSample::* duration)
    -> std::optional<SampleStatistics>
{
    if (samples.empty())
    {
        return std::nullopt;
    }
    auto durations = std::vector<std::chrono::nanoseconds> {};
    durations.reserve(samples.size());
    auto totalNanoseconds = std::uint64_t {};
    for (const auto& sample : samples)
    {
        const auto value = sample.*duration;
        durations.push_back(value);
        totalNanoseconds += static_cast<std::uint64_t>(value.count());
    }
    std::ranges::sort(durations);
    const std::uint64_t sampleCount {durations.size()};
    const auto meanWholeNanoseconds = totalNanoseconds / sampleCount;
    const auto meanRemainderNanoseconds = totalNanoseconds % sampleCount;
    const auto meanNanoseconds = static_cast<double>(meanWholeNanoseconds) +
                                 (static_cast<double>(meanRemainderNanoseconds) / static_cast<double>(sampleCount));
    return SampleStatistics {.sampleCount = durations.size(),
                             .meanNanoseconds = meanNanoseconds,
                             .p50 = nearestRank(durations, medianPercentile),
                             .p95 = nearestRank(durations, ninetyFifthPercentile),
                             .p99 = nearestRank(durations, ninetyNinthPercentile),
                             .minimum = durations.front(),
                             .maximum = durations.back()};
}

auto cpuDurationExcludingMeasuredWaits(const panda::rendering::FramePerformanceSample& sample)
    -> std::optional<std::chrono::nanoseconds>
{
    if (!sample.cpuPresentDuration || !sample.cpuFrameSlotWaitDuration || !sample.cpuAcquireDuration ||
        !sample.cpuImageWaitDuration)
    {
        return std::nullopt;
    }
    auto remaining = sample.cpuFrameDuration;
    const auto waits = std::array {*sample.cpuPresentDuration,
                                   *sample.cpuFrameSlotWaitDuration,
                                   *sample.cpuAcquireDuration,
                                   *sample.cpuImageWaitDuration};
    for (const auto wait : waits)
    {
        if (wait < std::chrono::nanoseconds::zero() || wait > remaining)
        {
            return std::nullopt;
        }
        remaining -= wait;
    }
    return remaining;
}
}

auto summarizeCpuFrameDuration(std::span<const panda::rendering::FramePerformanceSample> samples)
    -> std::optional<SampleStatistics>
{
    return summarizeDurations(samples, &panda::rendering::FramePerformanceSample::cpuFrameDuration);
}

auto summarizeGpuExecutionDuration(std::span<const panda::rendering::FramePerformanceSample> samples)
    -> std::optional<SampleStatistics>
{
    return summarizeDurations(samples, &panda::rendering::FramePerformanceSample::gpuExecutionDuration);
}

auto summarizeGpuShadowDuration(std::span<const panda::rendering::FramePerformanceSample> samples)
    -> std::optional<SampleStatistics>
{
    return summarizeDurations(samples, &panda::rendering::FramePerformanceSample::gpuShadowDuration);
}

auto summarizeGpuCameraAndOutputDuration(std::span<const panda::rendering::FramePerformanceSample> samples)
    -> std::optional<SampleStatistics>
{
    return summarizeDurations(samples, &panda::rendering::FramePerformanceSample::gpuCameraAndOutputDuration);
}

auto summarizeCpuExcludingMeasuredWaits(std::span<const panda::rendering::FramePerformanceSample> samples)
    -> std::optional<SampleStatistics>
{
    auto active = std::vector<panda::rendering::FramePerformanceSample> {};
    active.reserve(samples.size());
    for (const auto& sample : samples)
    {
        const auto duration = cpuDurationExcludingMeasuredWaits(sample);
        if (!duration)
        {
            return std::nullopt;
        }
        auto activeSample = panda::rendering::FramePerformanceSample {};
        activeSample.cpuFrameDuration = *duration;
        active.push_back(activeSample);
    }
    return summarizeCpuFrameDuration(active);
}
}
