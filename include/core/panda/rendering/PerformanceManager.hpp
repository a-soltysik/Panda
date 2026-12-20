#pragma once

/// @file
/// Public access to asynchronous performance measurements.

#include <chrono>
#include <cstdint>
#include <optional>
#include <panda/Error.hpp>
#include <vector>

namespace panda
{
class Engine;
}

namespace panda::detail
{
class EngineImpl;
class PerformanceManagerImpl;
}

namespace panda::rendering
{
/// @brief Performance measurement capabilities of the selected graphics queue.
struct PerformanceCapabilities
{
    /// Whether the graphics queue can record GPU timestamp queries.
    bool hasGpuTimestampQueries {false};
    /// Whether GPU timestamp sampling is enabled for this Engine.
    bool isGpuTimestampSamplingEnabled {false};
};

/// @brief Completed CPU and GPU timings for a submitted frame.
struct FramePerformanceSample
{
    /// Zero-based index of the submitted frame within this Engine.
    std::uint64_t frameIndex {0};
    /// CPU wall duration of Panda's frame call, including waits and queuing presentation; excludes caller work and display latency.
    std::chrono::nanoseconds cpuFrameDuration {};
    /// GPU time from the start to the end of this frame's rendering work, in nanoseconds.
    std::chrono::nanoseconds gpuExecutionDuration {};
    /// Host time spent in the presentation queue call, when the frame was presented to a window.
    std::optional<std::chrono::nanoseconds> cpuPresentDuration {};
    /// Host time spent waiting for the frame slot's previous submission, when measured.
    std::optional<std::chrono::nanoseconds> cpuFrameSlotWaitDuration {};
    /// Host time in swapchain image acquisition, when measured.
    std::optional<std::chrono::nanoseconds> cpuAcquireDuration {};
    /// Host time waiting for the acquired image's previous presentation, when measured.
    std::optional<std::chrono::nanoseconds> cpuImageWaitDuration {};
    /// GPU time from the beginning of rendering through the shadow pass.
    std::chrono::nanoseconds gpuShadowDuration {};
    /// GPU time after shadows through the end of the measured frame work.
    std::chrono::nanoseconds gpuCameraAndOutputDuration {};
};

/// @brief Engine-owned access to available performance samples.
/// Calls are serialized with other operations on the owning Engine. This object
/// is borrowed from Engine, keeps its address when Engine moves, and must not
/// outlive the moved-to Engine.
class PerformanceManager final
{
public:
    PerformanceManager(const PerformanceManager&) = delete;
    auto operator=(const PerformanceManager&) -> PerformanceManager& = delete;
    PerformanceManager(PerformanceManager&&) = delete;
    auto operator=(PerformanceManager&&) -> PerformanceManager& = delete;
    ~PerformanceManager() = default;

    /// @brief Peeks at the newest frame sample whose GPU timestamps are ready.
    /// @return A copy of the sample with the greatest frame index, or empty if no sample is ready;
    /// this call does not remove samples or wait for GPU work.
    /// Drain samples with a take method to keep the manager's pending sample storage bounded.
    [[nodiscard]] auto getLatestSample() -> Result<std::optional<FramePerformanceSample>>;

    /// @brief Takes the oldest frame sample whose GPU timestamps are ready.
    /// @return The sample with the smallest frame index, removed from the manager, or empty if no
    /// sample is ready; this call does not wait for GPU work.
    [[nodiscard]] auto takeNextSample() -> Result<std::optional<FramePerformanceSample>>;

    /// @brief Drains frame samples whose GPU timestamp queries are already available.
    /// @return Ready samples, or a backend error. This call does not wait for GPU work;
    /// samples remain buffered until returned. The result may allocate. The vector is empty
    /// if no sample is ready.
    [[nodiscard]] auto takeAvailableSamples() -> Result<std::vector<FramePerformanceSample>>;

private:
    friend class ::panda::Engine;
    friend class panda::detail::EngineImpl;

    explicit PerformanceManager(panda::detail::PerformanceManagerImpl& implementation) noexcept;

    panda::detail::PerformanceManagerImpl& _implementation;
};

}
