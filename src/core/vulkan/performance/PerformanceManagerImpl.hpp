#pragma once
#include <panda/Error.hpp>

// clang-format off
#include "VulkanHpp.hpp" // IWYU pragma: keep
#include <vulkan/vulkan.hpp>
// clang-format on

#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <panda/rendering/PerformanceManager.hpp>
#include <panda/submission/CompletionPoint.hpp>
#include <vector>

#include "SubmissionQueue.hpp"

namespace panda::detail
{
struct TimestampProperties
{
    std::uint32_t validBits {0};
    float periodNanoseconds {0.0F};
};

class PerformanceManagerImpl final
{
public:
    PerformanceManagerImpl(const vk::raii::Device& device,
                           SubmissionQueue& submissions,
                           TimestampProperties timestamps);

    [[nodiscard]] auto initialize() -> Result<void>;
    [[nodiscard]] auto getLatestSample() -> Result<std::optional<panda::rendering::FramePerformanceSample>>;
    [[nodiscard]] auto takeNextSample() -> Result<std::optional<panda::rendering::FramePerformanceSample>>;
    [[nodiscard]] auto takeAvailableSamples() -> Result<std::vector<panda::rendering::FramePerformanceSample>>;
    [[nodiscard]] auto recordStart(std::size_t slotIndex, vk::CommandBuffer command) -> Result<void>;
    void recordEnd(std::size_t slotIndex, vk::CommandBuffer command) const;
    void recordShadowEnd(std::size_t slotIndex, vk::CommandBuffer command) const;
    void markSubmitted(std::size_t slotIndex, panda::submission::CompletionPoint submissionPoint) noexcept;
    void recordCpuFrameDuration(std::size_t slotIndex, std::chrono::nanoseconds duration) noexcept;
    void recordCpuPresentDuration(std::size_t slotIndex, std::chrono::nanoseconds duration) noexcept;
    void recordCpuFrameSlotWaitDuration(std::size_t slotIndex, std::chrono::nanoseconds duration) noexcept;
    void recordCpuWindowWaitDurations(std::size_t slotIndex,
                                      std::chrono::nanoseconds acquire,
                                      std::chrono::nanoseconds imageWait) noexcept;

private:
    struct QuerySlot
    {
        vk::raii::QueryPool pool {nullptr};
        bool submitted {false};
        panda::submission::CompletionPoint submissionPoint;
        std::uint64_t frameIndex {0};
        std::chrono::nanoseconds cpuFrameDuration {};
        std::optional<std::chrono::nanoseconds> cpuPresentDuration;
        std::optional<std::chrono::nanoseconds> cpuFrameSlotWaitDuration;
        std::optional<std::chrono::nanoseconds> cpuAcquireDuration;
        std::optional<std::chrono::nanoseconds> cpuImageWaitDuration;
    };

    struct ReadySample
    {
        std::uint64_t frameIndex {0};
        panda::rendering::FramePerformanceSample sample;
    };

    [[nodiscard]] auto collect(std::size_t slotIndex) -> Result<bool>;
    [[nodiscard]] auto isSubmissionComplete(const QuerySlot& slot) -> Result<bool>;
    [[nodiscard]] auto collectCompleted(QuerySlot& slot) -> Result<bool>;
    [[nodiscard]] auto makeSample(const QuerySlot& slot, const std::array<std::uint64_t, 6>& values) const
        -> Result<panda::rendering::FramePerformanceSample>;
    [[nodiscard]] auto readReadyTimestamps(const QuerySlot& slot)
        -> Result<std::optional<std::array<std::uint64_t, 6>>>;
    [[nodiscard]] auto collectAvailableSamples() -> Result<void>;
    [[nodiscard]] auto duration(std::uint64_t start, std::uint64_t end) const -> Result<std::chrono::nanoseconds>;

    const vk::raii::Device& _device;
    SubmissionQueue& _submissions;
    std::uint32_t _timestampValidBits;
    float _timestampPeriodNanoseconds;
    std::array<QuerySlot, 4> _slots;
    std::vector<ReadySample> _readySamples;
    std::uint64_t _nextFrameIndex {0};
};
}
