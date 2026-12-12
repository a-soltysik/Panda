// clang-format off
#include "vulkan/VulkanHpp.hpp" // IWYU pragma: keep
// clang-format on

#include "vulkan/compute/ComputeCommand.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <iterator>
#include <limits>
#include <memory>
#include <panda/base/Error.hpp>
#include <panda/compute/ComputeResources.hpp>
#include <panda/resources/Buffer.hpp>
#include <panda/vulkan/Error.hpp>
#include <span>
#include <utility>
#include <vector>
#include <vulkan/vulkan.hpp>

#include "vulkan/VulkanError.hpp"
#include "vulkan/compute/ComputeProgramState.hpp"
#include "vulkan/renderer/DescriptorSets.hpp"
#include "vulkan/renderer/ShaderReflection.hpp"
#include "vulkan/resources/BufferResource.hpp"
#include "vulkan/resources/memory/MemoryPool.hpp"

namespace panda::detail
{
namespace
{
using BufferResource = ::panda::detail::BufferResource;
namespace resources = ::panda::core::vulkan::resources;
namespace renderer = ::panda::core::vulkan::renderer;
namespace vulkan_detail = ::panda::core::vulkan::detail;

auto validateRange(const ComputeBufferBinding& binding,
                   const resources::MemoryPool& pool,
                   const vk::PhysicalDeviceLimits& limits) -> Result<std::shared_ptr<BufferResource>>
{
    if (!binding.buffer.isValid())
    {
        return std::unexpected {makeError(ErrorCode::InvalidArgument, "Compute binding needs a valid buffer")};
    }
    const auto& buffer = BufferResource::getResource(binding.buffer);
    if (!buffer->belongsTo(pool) || buffer->isExternallyOwned() ||
        !(buffer->getUsage() & vk::BufferUsageFlagBits::eStorageBuffer))
    {
        return std::unexpected {
            makeError(ErrorCode::InvalidArgument, "Compute binding needs an available same-Engine storage buffer")};
    }
    if (binding.offset > buffer->getSize() || binding.size == 0 || binding.size > buffer->getSize() - binding.offset ||
        binding.size > limits.maxStorageBufferRange || binding.offset % limits.minStorageBufferOffsetAlignment != 0)
    {
        return std::unexpected {makeError(ErrorCode::InvalidArgument, "Compute storage buffer range is invalid")};
    }
    return buffer;
}

auto validateBindingNames(const ComputeResources& resources, const ComputeProgramState& program) -> Result<void>
{
    const auto bindings = resources.getBindings();
    if (bindings.size() != program.descriptors.size())
    {
        return std::unexpected {makeError(ErrorCode::InvalidArgument, "Compute bindings do not match the program")};
    }
    const auto hasInvalidName = std::ranges::any_of(bindings, [&](const auto& binding) {
        return std::ranges::count(bindings, binding.name, &ComputeBufferBinding::name) != 1 ||
               std::ranges::find(program.descriptors, binding.name, &renderer::ShaderDescriptor::name) ==
                   program.descriptors.end();
    });
    if (hasInvalidName)
    {
        return std::unexpected {makeError(ErrorCode::InvalidArgument, "Compute resource names are invalid")};
    }
    return {};
}

auto validateBufferBindings(const ComputeResources& computeResources,
                            const ComputeProgramState& program,
                            const resources::MemoryPool& pool,
                            std::vector<std::shared_ptr<BufferResource>>& buffers) -> Result<void>
{
    const auto bindings = computeResources.getBindings();
    const auto& limits = pool.getPhysicalDevice().getProperties().limits;
    for (const auto& descriptor : program.descriptors)
    {
        const auto binding = std::ranges::find(bindings, descriptor.name, &ComputeBufferBinding::name);
        if (binding == bindings.end())
        {
            return std::unexpected {makeError(ErrorCode::InvalidArgument, "Compute resource name is missing")};
        }
        auto buffer = validateRange(*binding, pool, limits);
        if (!buffer)
        {
            return std::unexpected {buffer.error()};
        }
        buffers.push_back(std::move(*buffer));
    }
    return {};
}

auto validateDispatchCounts(const std::array<std::uint32_t, 3>& counts,
                            const std::array<std::uint32_t, 3>& maximumGroupCounts) -> Result<void>
{
    if (std::ranges::any_of(counts, [](std::uint32_t count) {
            return count == 0;
        }))
    {
        return std::unexpected {makeError(ErrorCode::InvalidArgument, "Compute workgroup counts must be nonzero")};
    }
    const auto exceedsLimit = std::array {counts.at(0) > maximumGroupCounts.at(0),
                                          counts.at(1) > maximumGroupCounts.at(1),
                                          counts.at(2) > maximumGroupCounts.at(2)};
    if (std::ranges::any_of(exceedsLimit, [](bool exceeds) {
            return exceeds;
        }))
    {
        return std::unexpected {makeError(ErrorCode::Unsupported, "Compute dispatch exceeds device workgroup limits")};
    }
    return {};
}
}

ComputeCommand::ComputeCommand(const vk::raii::Device& device,
                               resources::MemoryPool& pool,
                               std::shared_ptr<const ComputeProgramState> program,
                               ComputeResources resources)
    : _device {device},
      _pool {pool},
      _program {std::move(program)},
      _resources {std::move(resources)}
{
    const auto& limits = pool.getPhysicalDevice().getProperties().limits;
    std::ranges::copy(limits.maxComputeWorkGroupCount, _maximumGroupCounts.begin());
}

auto ComputeCommand::create(CreateInfo info) -> Result<std::unique_ptr<ComputeCommand>>
{
    if (!info.program || std::addressof(info.program->device) != std::addressof(info.device))
    {
        return std::unexpected {makeError(ErrorCode::InvalidArgument, "Compute program belongs to another Engine")};
    }
    auto packet = std::unique_ptr<ComputeCommand> {
        new ComputeCommand {info.device, info.pool, std::move(info.program), std::move(info.resources)}
    };
    if (const auto initialized = packet->initialize(info.queueFamily); !initialized)
    {
        return std::unexpected {initialized.error()};
    }
    return packet;
}

auto ComputeCommand::initialize(std::uint32_t queueFamily) -> Result<void>
{
    if (const auto validated = validateResources(); !validated)
    {
        return validated;
    }
    if (const auto descriptors = createDescriptorSets(); !descriptors)
    {
        return descriptors;
    }
    if (const auto commandBuffer = createCommandBuffer(queueFamily); !commandBuffer)
    {
        return commandBuffer;
    }
    return begin();
}

auto ComputeCommand::createCommandBuffer(std::uint32_t queueFamily) -> Result<void>
{
    const auto poolInfo =
        vk::CommandPoolCreateInfo {.flags = vk::CommandPoolCreateFlagBits::eTransient, .queueFamilyIndex = queueFamily};
    auto commandPool = vulkan_detail::checkedCreation(_device.createCommandPool(poolInfo));
    if (!commandPool)
    {
        return std::unexpected {commandPool.error()};
    }
    _commandPool = std::move(*commandPool);
    const auto allocation = vk::CommandBufferAllocateInfo {.commandPool = *_commandPool,
                                                           .level = vk::CommandBufferLevel::ePrimary,
                                                           .commandBufferCount = 1};
    auto commands = _device.allocateCommandBuffers(allocation);
    if (commands.result != vk::Result::eSuccess)
    {
        return std::unexpected {makeVulkanError(commands.result)};
    }
    _command = std::move(commands.value.front());
    return {};
}

auto ComputeCommand::validateResources() -> Result<void>
{
    if (const auto names = validateBindingNames(_resources, *_program); !names)
    {
        return names;
    }
    return validateBufferBindings(_resources, *_program, _pool, _buffers);
}

auto ComputeCommand::createDescriptorSets() -> Result<void>
{
    if (_program->descriptors.empty())
    {
        return {};
    }
    auto bindings = std::vector<vk::DescriptorSetLayoutBinding> {};
    std::ranges::transform(_program->descriptors, std::back_inserter(bindings), [](const auto& descriptor) {
        return vk::DescriptorSetLayoutBinding {.binding = descriptor.binding,
                                               .descriptorType = vk::DescriptorType::eStorageBuffer,
                                               .descriptorCount = 1,
                                               .stageFlags = vk::ShaderStageFlagBits::eCompute};
    });
    auto sets = renderer::createDescriptorSets(_device, *_program->descriptorSetLayout, bindings, 1);
    if (!sets)
    {
        return std::unexpected {sets.error()};
    }
    _descriptorPool = std::move(sets->pool);
    _descriptorSets = std::move(sets->sets);
    return recordBindings();
}

auto ComputeCommand::recordBindings() -> Result<void>
{
    auto buffers = std::vector<vk::DescriptorBufferInfo> {};
    auto writes = std::vector<vk::WriteDescriptorSet> {};
    buffers.reserve(_program->descriptors.size());
    writes.reserve(_program->descriptors.size());
    for (std::size_t index = 0; index < _program->descriptors.size(); ++index)
    {
        const auto& descriptor = _program->descriptors.at(index);
        const auto binding = std::ranges::find(_resources.getBindings(), descriptor.name, &ComputeBufferBinding::name);
        buffers.push_back(
            {.buffer = _buffers.at(index)->getNative(), .offset = binding->offset, .range = binding->size});
        writes.push_back({.dstSet = *_descriptorSets.front(),
                          .dstBinding = descriptor.binding,
                          .descriptorCount = 1,
                          .descriptorType = vk::DescriptorType::eStorageBuffer,
                          .pBufferInfo = &buffers.back()});
    }
    _device.updateDescriptorSets(writes, {});
    return {};
}

auto ComputeCommand::begin() -> Result<void>
{
    const auto begun =
        _command.begin(vk::CommandBufferBeginInfo {.flags = vk::CommandBufferUsageFlagBits::eOneTimeSubmit});
    if (begun != vk::Result::eSuccess)
    {
        return std::unexpected {makeVulkanError(begun)};
    }
    _command.bindPipeline(vk::PipelineBindPoint::eCompute, *_program->pipeline);
    if (!_descriptorSets.empty())
    {
        const auto set = *_descriptorSets.front();
        const auto sets = std::array {set};
        static constexpr auto dynamicOffsets = std::array<std::uint32_t, 0> {};
        _command.bindDescriptorSets(vk::PipelineBindPoint::eCompute,
                                    *_program->pipelineLayout,
                                    0,
                                    sets,
                                    dynamicOffsets);
    }
    return recordMemoryBarrier(vk::PipelineStageFlagBits2::eAllCommands,
                               vk::AccessFlagBits2::eMemoryRead | vk::AccessFlagBits2::eMemoryWrite,
                               vk::PipelineStageFlagBits2::eComputeShader,
                               vk::AccessFlagBits2::eShaderRead | vk::AccessFlagBits2::eShaderWrite);
}

auto ComputeCommand::dispatch(std::uint32_t x, std::uint32_t y, std::uint32_t z) -> Result<void>
{
    if (_program->pushConstantSize != 0 && !_pushConstantsSet)
    {
        return std::unexpected {
            makeError(ErrorCode::InvalidArgument, "Compute push constants must be set before dispatch")};
    }
    const auto counts = std::array {x, y, z};
    if (const auto valid = validateDispatchCounts(counts, _maximumGroupCounts); !valid)
    {
        return valid;
    }
    if (_dispatchCount == std::numeric_limits<std::uint32_t>::max())
    {
        return std::unexpected {
            makeError(ErrorCode::ResourceExhausted, "Compute command contains too many dispatches")};
    }
    _command.dispatch(x, y, z);
    ++_dispatchCount;
    return recordMemoryBarrier(vk::PipelineStageFlagBits2::eComputeShader,
                               vk::AccessFlagBits2::eShaderWrite,
                               vk::PipelineStageFlagBits2::eAllCommands,
                               vk::AccessFlagBits2::eMemoryRead | vk::AccessFlagBits2::eMemoryWrite);
}

auto ComputeCommand::setPushConstants(std::span<const std::byte> bytes) -> Result<void>
{
    if (_program->pushConstantSize == 0 || bytes.size() != _program->pushConstantSize)
    {
        return std::unexpected {
            makeError(ErrorCode::InvalidArgument, "Compute push-constant size does not match the program")};
    }
    const auto values = vk::ArrayProxy<const std::byte> {static_cast<std::uint32_t>(bytes.size()), bytes.data()};
    _command.pushConstants(*_program->pipelineLayout, vk::ShaderStageFlagBits::eCompute, 0, values);
    _pushConstantsSet = true;
    return {};
}

auto ComputeCommand::end() -> Result<void>
{
    const auto ended = _command.end();
    return ended == vk::Result::eSuccess ? Result<void> {} : Result<void> {std::unexpected {makeVulkanError(ended)}};
}

auto ComputeCommand::recordMemoryBarrier(vk::PipelineStageFlags2 sourceStage,
                                         vk::AccessFlags2 sourceAccess,
                                         vk::PipelineStageFlags2 destinationStage,
                                         vk::AccessFlags2 destinationAccess) -> Result<void>
{
    const auto barrier = vk::MemoryBarrier2 {.srcStageMask = sourceStage,
                                             .srcAccessMask = sourceAccess,
                                             .dstStageMask = destinationStage,
                                             .dstAccessMask = destinationAccess};
    const auto dependency = vk::DependencyInfo {.memoryBarrierCount = 1, .pMemoryBarriers = &barrier};
    _command.pipelineBarrier2(dependency);
    return {};
}

auto ComputeCommand::getDispatchCount() const noexcept -> std::uint32_t
{
    return _dispatchCount;
}

auto ComputeCommand::getCommand() const noexcept -> vk::CommandBuffer
{
    return *_command;
}
}
