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
#include <memory>
#include <panda/Error.hpp>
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

namespace panda::detail
{
namespace
{
using BufferResource = ::panda::detail::BufferResource;
namespace renderer = ::panda::core::vulkan::renderer;
namespace vulkan_detail = ::panda::core::vulkan::detail;
}

ComputeCommand::ComputeCommand(const vk::raii::Device& device,
                               std::shared_ptr<const ComputeProgramState> program,
                               panda::compute::ComputeResources resources,
                               std::vector<std::shared_ptr<BufferResource>> buffers)
    : _device {device},
      _program {std::move(program)},
      _resources {std::move(resources)},
      _buffers {std::move(buffers)}
{
}

auto ComputeCommand::create(CreateInfo info) -> Result<std::unique_ptr<ComputeCommand>>
{
    if (!info.program || std::addressof(info.program->device) != std::addressof(info.device))
    {
        return std::unexpected {makeError(ErrorCode::InvalidArgument, "Compute program belongs to another Engine")};
    }
    auto packet = std::unique_ptr<ComputeCommand> {
        new ComputeCommand {info.device, std::move(info.program), std::move(info.resources), std::move(info.buffers)}
    };
    if (const auto initialized = packet->initialize(info.queueFamily); !initialized)
    {
        return std::unexpected {initialized.error()};
    }
    return packet;
}

auto ComputeCommand::initialize(std::uint32_t queueFamily) -> Result<void>
{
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
        return std::unexpected {panda::vulkan::makeVulkanError(commands.result)};
    }
    _command = std::move(commands.value.front());
    return {};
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
        const auto binding =
            std::ranges::find(_resources.getBindings(), descriptor.name, &panda::compute::ComputeBufferBinding::name);
        buffers.push_back({.buffer = _buffers.at(index)->getNative(),
                           .offset = binding->range.offsetBytes,
                           .range = binding->range.sizeBytes});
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
        return std::unexpected {panda::vulkan::makeVulkanError(begun)};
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
    _command.dispatch(x, y, z);
    return recordMemoryBarrier(vk::PipelineStageFlagBits2::eComputeShader,
                               vk::AccessFlagBits2::eShaderWrite,
                               vk::PipelineStageFlagBits2::eAllCommands,
                               vk::AccessFlagBits2::eMemoryRead | vk::AccessFlagBits2::eMemoryWrite);
}

auto ComputeCommand::setPushConstants(std::span<const std::byte> bytes) -> Result<void>
{
    const auto values = vk::ArrayProxy<const std::byte> {static_cast<std::uint32_t>(bytes.size()), bytes.data()};
    _command.pushConstants(*_program->pipelineLayout, vk::ShaderStageFlagBits::eCompute, 0, values);
    return {};
}

auto ComputeCommand::end() -> Result<void>
{
    const auto ended = _command.end();
    return ended == vk::Result::eSuccess ? Result<void> {}
                                         : Result<void> {std::unexpected {panda::vulkan::makeVulkanError(ended)}};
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

auto ComputeCommand::getCommand() const noexcept -> vk::CommandBuffer
{
    return *_command;
}
}
