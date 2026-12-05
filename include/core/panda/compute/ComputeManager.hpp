#pragma once

/// @file
/// Application-driven Vulkan compute submission on one Engine queue.

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <panda/base/Error.hpp>
#include <panda/compute/ComputeEncoder.hpp>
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

/// @brief Records zero or more Vulkan dispatches synchronously into a bounded submission.
using ComputeWorkCallback = std::function<Result<void>(ComputeEncoder&)>;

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

    /// @brief Records the callback's dispatches and submits them as one queue operation.
    /// The callback runs synchronously and the encoder cannot escape. A callback error
    /// discards its unsubmitted command buffer. The program and buffers remain retained
    /// through the returned completion point; compute writes are made visible to later
    /// compute and graphics shader accesses on this Engine queue. No CPU wait is performed.
    /// @return A completion point after submission, or a validation/backend error.
    [[nodiscard]] auto submitWork(const ComputeProgram& program,
                                  const ComputeResources& resources,
                                  const ComputeWorkCallback& work) const -> Result<CompletionPoint>;

private:
    friend class Engine;
    friend class SubmissionManager;

    class Impl;
    explicit ComputeManager(core::vulkan::compute::ComputeManagerCreateInfo createInfo);
    void collectCompleted() noexcept;
    [[nodiscard]] auto drain(std::uint64_t timeoutNanoseconds) -> Result<void>;

    std::unique_ptr<Impl> _implementation;
};
}
