// clang-format off
#include "vulkan/VulkanHpp.hpp" // IWYU pragma: keep
// clang-format on

#include <array>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <list>
#include <memory>
#include <panda/Error.hpp>
#include <panda/compute/ComputeBatch.hpp>
#include <panda/compute/ComputeManager.hpp>
#include <panda/compute/ComputeProgram.hpp>
#include <panda/compute/ComputeResources.hpp>
#include <panda/diagnostics/Assert.hpp>
#include <panda/submission/CompletionPoint.hpp>
#include <utility>
#include <vector>

#include "ComputeBatchImpl.hpp"
#include "vulkan/SubmissionQueue.hpp"
#include "vulkan/compute/ComputeCommand.hpp"
#include "vulkan/compute/ComputeManagerCreateInfo.hpp"
#include "vulkan/resources/memory/MemoryPool.hpp"
#include "vulkan/upload/UploadManager.hpp"

namespace panda::compute
{
class ComputeManager::Impl final
{
public:
    explicit Impl(core::vulkan::compute::ComputeManagerCreateInfo createInfo);
    Impl(const Impl&) = delete;
    auto operator=(const Impl&) -> Impl& = delete;
    Impl(Impl&&) = delete;
    auto operator=(Impl&&) -> Impl& = delete;
    ~Impl();

private:
    friend class ComputeManager;

    [[nodiscard]] auto prepare(std::shared_ptr<const detail::ComputeProgramState> program,
                               const ComputeResources& resources,
                               std::vector<std::shared_ptr<detail::BufferResource>> buffers)
        -> Result<std::unique_ptr<detail::ComputeCommand>>;
    [[nodiscard]] auto commit(std::unique_ptr<detail::ComputeCommand> command)
        -> Result<panda::submission::CompletionPoint>;
    void collectCompleted() noexcept;
    [[nodiscard]] auto drain(std::uint64_t timeoutNanoseconds) -> Result<void>;
    [[nodiscard]] auto hasActiveBatches() const noexcept -> bool;
    void retainBatch() noexcept;
    void releaseBatch();

    struct PendingCompute
    {
        std::uint64_t completion {};
        std::unique_ptr<detail::ComputeCommand> command;
    };

    [[nodiscard]] auto collect() -> Result<void>;

    const vk::raii::Device& _device;
    core::vulkan::resources::MemoryPool& _pool;
    detail::SubmissionQueue& _submissions;
    core::vulkan::upload::UploadManager& _uploads;
    std::uint32_t _queueFamily;
    std::list<PendingCompute> _pending;
    std::size_t _activeBatches {0};
};

ComputeManager::Impl::Impl(core::vulkan::compute::ComputeManagerCreateInfo createInfo)
    : _device {createInfo.device},
      _pool {createInfo.pool},
      _submissions {createInfo.submissions},
      _uploads {createInfo.uploads},
      _queueFamily {createInfo.queueFamily}
{
}

ComputeManager::Impl::~Impl()
{
    expect(_activeBatches == 0, "Compute manager destroyed with live batches");
    expect(_pending.empty(), "Compute manager destroyed with pending GPU work");
}

auto ComputeManager::Impl::prepare(std::shared_ptr<const detail::ComputeProgramState> program,
                                   const ComputeResources& resources,
                                   std::vector<std::shared_ptr<detail::BufferResource>> buffers)
    -> Result<std::unique_ptr<detail::ComputeCommand>>
{
    if (const auto uploads = _uploads.collect(); !uploads)
    {
        return std::unexpected {uploads.error()};
    }
    if (const auto collected = collect(); !collected)
    {
        return std::unexpected {collected.error()};
    }
    if (const auto ready = _submissions.prepareSubmit(); !ready)
    {
        return std::unexpected {ready.error()};
    }
    return detail::ComputeCommand::create(detail::ComputeCommand::CreateInfo {.device = _device,
                                                                              .queueFamily = _queueFamily,
                                                                              .program = std::move(program),
                                                                              .resources = resources,
                                                                              .buffers = std::move(buffers)});
}

auto ComputeManager::Impl::commit(std::unique_ptr<detail::ComputeCommand> command)
    -> Result<panda::submission::CompletionPoint>
{
    _pending.push_back(PendingCompute {.command = std::move(command)});
    const auto submitted = _submissions.submit(_pending.back().command->getCommand(), {}, {});
    if (!submitted)
    {
        _pending.pop_back();
        return std::unexpected {submitted.error()};
    }
    _pending.back().completion = *submitted;
    return _submissions.getPoint(*submitted);
}

auto ComputeManager::Impl::collect() -> Result<void>
{
    if (_pending.empty())
    {
        return {};
    }
    return _submissions.poll(_submissions.getPoint(_pending.back().completion)).transform([this](bool) {
        collectCompleted();
    });
}

void ComputeManager::Impl::collectCompleted() noexcept
{
    while (!_pending.empty() && _pending.front().completion <= _submissions.getCompletedValue())
    {
        _pending.pop_front();
    }
}

auto ComputeManager::Impl::drain(std::uint64_t timeoutNanoseconds) -> Result<void>
{
    if (_pending.empty())
    {
        return {};
    }
    return _submissions.waitValue(_pending.back().completion, timeoutNanoseconds)
        .and_then([&](panda::submission::WaitStatus status) {
            if (status == panda::submission::WaitStatus::Timeout)
            {
                return Result<void> {
                    std::unexpected {makeError(ErrorCode::Timeout, "Compute submission drain timed out")}};
            }
            collectCompleted();
            return Result<void> {};
        });
}

auto ComputeManager::Impl::hasActiveBatches() const noexcept -> bool
{
    return _activeBatches != 0;
}

void ComputeManager::Impl::retainBatch() noexcept
{
    ++_activeBatches;
}

void ComputeManager::Impl::releaseBatch()
{
    expect(_activeBatches != 0, "Compute batch ownership was lost");
    --_activeBatches;
}

ComputeManager::ComputeManager(core::vulkan::compute::ComputeManagerCreateInfo createInfo)
    : _implementation {std::make_unique<Impl>(createInfo)}
{
}

ComputeManager::~ComputeManager() = default;

auto ComputeManager::createBatch(const ComputeProgram& program, const ComputeResources& resources) const
    -> Result<ComputeBatch>
{
    if (!program.isValid())
    {
        return std::unexpected {makeError(ErrorCode::InvalidArgument, "Compute batch needs a valid program")};
    }
    auto snapshot = program.snapshot();
    const auto& limits = _implementation->_pool.getPhysicalDevice().getProperties().limits;
    const auto maximumGroupCounts = std::array {limits.maxComputeWorkGroupCount[0],
                                                limits.maxComputeWorkGroupCount[1],
                                                limits.maxComputeWorkGroupCount[2]};
    auto batch = std::make_unique<detail::ComputeBatchImpl>(*this, std::move(snapshot), resources, maximumGroupCounts);
    if (const auto validated = batch->validateResources(_implementation->_device, _implementation->_pool); !validated)
    {
        return std::unexpected {validated.error()};
    }
    return ComputeBatch {std::move(batch)};
}

auto ComputeManager::submitBatch(const detail::ComputeBatchImpl& batch) const
    -> Result<panda::submission::CompletionPoint>
{
    auto buffers = batch.validateResources(_implementation->_device, _implementation->_pool);
    if (!buffers)
    {
        return std::unexpected {buffers.error()};
    }
    auto command = _implementation->prepare(batch._program, batch._resources, std::move(*buffers));
    if (!command)
    {
        return std::unexpected {command.error()};
    }
    if (const auto recorded = batch.recordNativeCommands(**command); !recorded)
    {
        return std::unexpected {recorded.error()};
    }
    if (const auto ended = (*command)->end(); !ended)
    {
        return std::unexpected {ended.error()};
    }
    return _implementation->commit(std::move(*command));
}

void ComputeManager::collectCompleted() noexcept
{
    _implementation->collectCompleted();
}

auto ComputeManager::drain(std::uint64_t timeoutNanoseconds) -> Result<void>
{
    return _implementation->drain(timeoutNanoseconds);
}

void ComputeManager::retainBatch() const noexcept
{
    _implementation->retainBatch();
}

void ComputeManager::releaseBatch() const noexcept
{
    _implementation->releaseBatch();
}

auto ComputeManager::hasActiveBatches() const noexcept -> bool
{
    return _implementation->hasActiveBatches();
}

}
