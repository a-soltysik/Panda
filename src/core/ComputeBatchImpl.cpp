// clang-format off
#include "vulkan/VulkanHpp.hpp" // IWYU pragma: keep
#include <vulkan/vulkan.hpp>
// clang-format on

#include "ComputeBatchImpl.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <memory>
#include <panda/Error.hpp>
#include <panda/compute/ComputeManager.hpp>
#include <panda/compute/ComputeResources.hpp>
#include <panda/resources/Buffer.hpp>
#include <panda/submission/CompletionPoint.hpp>
#include <span>
#include <utility>
#include <variant>
#include <vector>

#include "vulkan/compute/ComputeCommand.hpp"
#include "vulkan/compute/ComputeProgramState.hpp"
#include "vulkan/renderer/ShaderReflection.hpp"
#include "vulkan/resources/BufferResource.hpp"
#include "vulkan/resources/memory/MemoryPool.hpp"

namespace panda::detail
{
namespace
{
auto validateComputeBindingNames(const panda::compute::ComputeResources& resources, const ComputeProgramState& program)
    -> Result<void>
{
    const auto bindings = resources.getBindings();
    if (bindings.size() != program.descriptors.size())
    {
        return std::unexpected {makeError(ErrorCode::InvalidArgument, "Compute bindings do not match the program")};
    }
    const auto hasInvalidName = std::ranges::any_of(bindings, [&](const auto& binding) {
        return std::ranges::count(bindings, binding.name, &panda::compute::ComputeBufferBinding::name) != 1 ||
               std::ranges::find(program.descriptors, binding.name, &core::vulkan::renderer::ShaderDescriptor::name) ==
                   program.descriptors.end();
    });
    if (hasInvalidName)
    {
        return std::unexpected {makeError(ErrorCode::InvalidArgument, "Compute resource names are invalid")};
    }
    return {};
}

auto validateComputeBuffer(const panda::compute::ComputeBufferBinding& binding,
                           const core::vulkan::resources::MemoryPool& pool,
                           const vk::PhysicalDeviceLimits& limits) -> Result<std::shared_ptr<BufferResource>>
{
    const auto& range = binding.range;
    if (!range.buffer.isValid())
    {
        return std::unexpected {makeError(ErrorCode::InvalidArgument, "Compute binding needs a valid buffer")};
    }
    const auto& buffer = BufferResource::getResource(range.buffer);
    if (!buffer->belongsTo(pool) || buffer->isExternallyOwned() ||
        !(buffer->getUsage() & vk::BufferUsageFlagBits::eStorageBuffer))
    {
        return std::unexpected {
            makeError(ErrorCode::InvalidArgument, "Compute binding needs an available same-Engine storage buffer")};
    }
    if (range.offsetBytes > buffer->getSize() || range.sizeBytes == 0 ||
        range.sizeBytes > buffer->getSize() - range.offsetBytes || range.sizeBytes > limits.maxStorageBufferRange ||
        range.offsetBytes % limits.minStorageBufferOffsetAlignment != 0)
    {
        return std::unexpected {makeError(ErrorCode::InvalidArgument, "Compute storage buffer range is invalid")};
    }
    return buffer;
}
}

ComputeBatchImpl::ComputeBatchImpl(const panda::compute::ComputeManager& manager,
                                   std::shared_ptr<const ComputeProgramState> program,
                                   panda::compute::ComputeResources resources,
                                   std::array<std::uint32_t, 3> maximumGroupCounts)
    : _manager {manager},
      _program {std::move(program)},
      _resources {std::move(resources)},
      _maximumGroupCounts {maximumGroupCounts}
{
    _manager.retainBatch();
}

ComputeBatchImpl::~ComputeBatchImpl()
{
    _manager.releaseBatch();
}

auto ComputeBatchImpl::setPushConstants(std::span<const std::byte> bytes) -> Result<void>
{
    if (_program->pushConstantSize == 0 || bytes.size() != _program->pushConstantSize)
    {
        return std::unexpected {
            makeError(ErrorCode::InvalidArgument, "Compute push-constant size does not match the program")};
    }
    _operations.emplace_back(PushConstants {
        .bytes = {bytes.begin(), bytes.end()}
    });
    _pushConstantsSet = true;
    return {};
}

auto ComputeBatchImpl::dispatch(std::uint32_t x, std::uint32_t y, std::uint32_t z) -> Result<void>
{
    if (_program->pushConstantSize != 0 && !_pushConstantsSet)
    {
        return std::unexpected {
            makeError(ErrorCode::InvalidArgument, "Compute push constants must be set before dispatch")};
    }
    const auto counts = std::array {x, y, z};
    if (std::ranges::any_of(counts, [](std::uint32_t count) {
            return count == 0;
        }))
    {
        return std::unexpected {makeError(ErrorCode::InvalidArgument, "Compute workgroup counts must be nonzero")};
    }
    for (auto index = std::size_t {0}; index < counts.size(); ++index)
    {
        if (counts.at(index) > _maximumGroupCounts.at(index))
        {
            return std::unexpected {
                makeError(ErrorCode::Unsupported, "Compute dispatch exceeds device workgroup limits")};
        }
    }
    _operations.emplace_back(Dispatch {.groupCounts = counts});
    _hasDispatch = true;
    return {};
}

auto ComputeBatchImpl::submit() const -> Result<panda::submission::CompletionPoint>
{
    if (!_hasDispatch)
    {
        return std::unexpected {makeError(ErrorCode::InvalidArgument, "Compute batch contains no dispatches")};
    }
    return _manager.submitBatch(*this);
}

auto ComputeBatchImpl::recordOperation(ComputeCommand& command, const PushConstants& operation) -> Result<void>
{
    return command.setPushConstants(operation.bytes);
}

auto ComputeBatchImpl::recordOperation(ComputeCommand& command, const Dispatch& operation) -> Result<void>
{
    return command.dispatch(operation.groupCounts.at(0), operation.groupCounts.at(1), operation.groupCounts.at(2));
}

auto ComputeBatchImpl::recordNativeCommands(ComputeCommand& command) const -> Result<void>
{
    for (const auto& operation : _operations)
    {
        const auto recorded = std::visit(
            [&](const auto& item) {
                return recordOperation(command, item);
            },
            operation);
        if (!recorded)
        {
            return std::unexpected {recorded.error()};
        }
    }
    return {};
}

auto ComputeBatchImpl::validateResources(const vk::raii::Device& device,
                                         const core::vulkan::resources::MemoryPool& pool) const
    -> Result<std::vector<std::shared_ptr<BufferResource>>>
{
    if (std::addressof(_program->device) != std::addressof(device))
    {
        return std::unexpected {makeError(ErrorCode::InvalidArgument, "Compute program belongs to another Engine")};
    }
    if (const auto names = validateComputeBindingNames(_resources, *_program); !names)
    {
        return std::unexpected {names.error()};
    }
    auto buffers = std::vector<std::shared_ptr<BufferResource>> {};
    const auto bindings = _resources.getBindings();
    const auto& limits = pool.getPhysicalDevice().getProperties().limits;
    for (const auto& descriptor : _program->descriptors)
    {
        const auto binding = std::ranges::find(bindings, descriptor.name, &panda::compute::ComputeBufferBinding::name);
        auto buffer = validateComputeBuffer(*binding, pool, limits);
        if (!buffer)
        {
            return std::unexpected {buffer.error()};
        }
        buffers.push_back(std::move(*buffer));
    }
    return buffers;
}
}
