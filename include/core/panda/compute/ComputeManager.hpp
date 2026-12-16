#pragma once

/// @file
/// Application-driven Vulkan compute submission on one Engine queue.

#include <cstddef>
#include <cstdint>
#include <memory>
#include <panda/base/Error.hpp>
#include <panda/compute/ComputeBatch.hpp>
#include <panda/compute/ComputeProgram.hpp>
#include <panda/compute/ComputeResources.hpp>
#include <panda/submission/CompletionPoint.hpp>
#include <span>

namespace vk::raii
{
class Device;
}

namespace panda
{
class Engine;
class SubmissionManager;

namespace core::vulkan
{
namespace resources
{
class MemoryPool;
}

namespace upload
{
class UploadManager;
}

namespace compute
{
struct ComputeManagerCreateInfo;
}
}

namespace detail
{
class SubmissionQueue;
}

/// @brief Submits application-owned Vulkan compute work for one Engine.
/// This facade is borrowed from Engine and serializes with its rendering and uploads.
class ComputeManager final
{
public:
    ComputeManager(const ComputeManager&) = delete;
    auto operator=(const ComputeManager&) -> ComputeManager& = delete;
    ComputeManager(ComputeManager&&) = delete;
    auto operator=(ComputeManager&&) -> ComputeManager& = delete;
    ~ComputeManager();

    /// @brief Captures the program version and validates resources for a deferred batch.
    /// @param program Same-Engine compute program to capture.
    /// @param resources Named storage-buffer bindings retained by the batch.
    /// @return A batch borrowing this Engine, or a validation/backend error.
    [[nodiscard]] auto createBatch(const ComputeProgram& program, const ComputeResources& resources) const
        -> Result<ComputeBatch>;

private:
    friend class Engine;
    friend class SubmissionManager;
    friend class detail::ComputeBatchImpl;

    class Impl;
    explicit ComputeManager(core::vulkan::compute::ComputeManagerCreateInfo createInfo);
    [[nodiscard]] auto submitBatch(const detail::ComputeBatchImpl& batch) const -> Result<CompletionPoint>;
    void retainBatch() const noexcept;
    void releaseBatch() const noexcept;
    [[nodiscard]] auto hasActiveBatches() const noexcept -> bool;
    void collectCompleted() noexcept;
    [[nodiscard]] auto drain(std::uint64_t timeoutNanoseconds) -> Result<void>;

    std::unique_ptr<Impl> _implementation;
};
}
