// clang-format off
#include "vulkan/VulkanHpp.hpp" // IWYU pragma: keep
// clang-format on

#include <cstdint>
#include <exception>
#include <expected>
#include <list>
#include <memory>
#include <panda/base/Error.hpp>
#include <panda/compute/ComputeEncoder.hpp>
#include <panda/compute/ComputeManager.hpp>
#include <panda/compute/ComputeProgram.hpp>
#include <panda/compute/ComputeResources.hpp>
#include <panda/diagnostics/Assert.hpp>
#include <panda/submission/CompletionPoint.hpp>
#include <string>
#include <utility>

#include "vulkan/SubmissionQueue.hpp"
#include "vulkan/compute/ComputeCommand.hpp"
#include "vulkan/compute/ComputeManagerCreateInfo.hpp"
#include "vulkan/resources/memory/MemoryPool.hpp"
#include "vulkan/upload/UploadManager.hpp"

namespace panda
{
namespace
{
auto recordComputeWork(const ComputeWorkCallback& work, ComputeEncoder& encoder) -> Result<void>
{
    try
    {
        return work(encoder);
    }
    catch (const std::exception& exception)
    {
        return std::unexpected {
            makeError(ErrorCode::BackendFailure, std::string {"Compute callback threw: "} + exception.what())};
    }
    catch (...)
    {
        return std::unexpected {makeError(ErrorCode::BackendFailure, "Compute callback threw an unknown exception")};
    }
}

auto recordComputeCommands(const ComputeWorkCallback& work, ComputeEncoder& encoder, detail::ComputeCommand& command)
    -> Result<void>
{
    if (const auto recorded = recordComputeWork(work, encoder); !recorded)
    {
        return recorded;
    }
    if (command.getDispatchCount() == 0)
    {
        return std::unexpected {makeError(ErrorCode::InvalidArgument, "Compute callback recorded no dispatches")};
    }
    return command.end();
}
}

class ComputeManager::Impl final
{
public:
    explicit Impl(core::vulkan::compute::ComputeManagerCreateInfo createInfo);
    Impl(const Impl&) = delete;
    auto operator=(const Impl&) -> Impl& = delete;
    Impl(Impl&&) = delete;
    auto operator=(Impl&&) -> Impl& = delete;
    ~Impl();
    [[nodiscard]] auto prepare(std::shared_ptr<const detail::ComputeProgramState> program,
                               const ComputeResources& resources) -> Result<std::unique_ptr<detail::ComputeCommand>>;
    [[nodiscard]] auto commit(std::unique_ptr<detail::ComputeCommand> command) -> Result<CompletionPoint>;
    void collectCompleted() noexcept;
    [[nodiscard]] auto drain(std::uint64_t timeoutNanoseconds) -> Result<void>;

private:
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
    expect(_pending.empty(), "Compute manager destroyed with pending GPU work");
}

auto ComputeManager::Impl::prepare(std::shared_ptr<const detail::ComputeProgramState> program,
                                   const ComputeResources& resources) -> Result<std::unique_ptr<detail::ComputeCommand>>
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
                                                                              .pool = _pool,
                                                                              .queueFamily = _queueFamily,
                                                                              .program = std::move(program),
                                                                              .resources = resources});
}

auto ComputeManager::Impl::commit(std::unique_ptr<detail::ComputeCommand> command) -> Result<CompletionPoint>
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
    return _submissions.waitValue(_pending.back().completion, timeoutNanoseconds).and_then([&](WaitStatus status) {
        if (status == WaitStatus::Timeout)
        {
            return Result<void> {std::unexpected {makeError(ErrorCode::Timeout, "Compute submission drain timed out")}};
        }
        collectCompleted();
        return Result<void> {};
    });
}

ComputeManager::ComputeManager(core::vulkan::compute::ComputeManagerCreateInfo createInfo)
    : _implementation {std::make_unique<Impl>(createInfo)}
{
}

ComputeManager::~ComputeManager() = default;

auto ComputeManager::submitWork(const ComputeProgram& program,
                                const ComputeResources& resources,
                                const ComputeWorkCallback& work) const -> Result<CompletionPoint>
{
    if (!program.isValid() || !work)
    {
        return std::unexpected {
            makeError(ErrorCode::InvalidArgument, "Compute submission needs a program and callback")};
    }
    auto command = _implementation->prepare(program.snapshot(), resources);
    if (!command)
    {
        return std::unexpected {command.error()};
    }
    auto encoder = ComputeEncoder {**command};
    if (const auto recorded = recordComputeCommands(work, encoder, **command); !recorded)
    {
        return std::unexpected {recorded.error()};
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

}
