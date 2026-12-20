#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <panda/Error.hpp>
#include <panda/compute/ComputeProgram.hpp>
#include <panda/compute/ComputeResources.hpp>
#include <span>
#include <vector>

#include "vulkan/VulkanHpp.hpp"
#include "vulkan/compute/ComputeProgramState.hpp"

namespace panda::detail
{
class BufferResource;

// Owns the descriptor and command pools, bound buffers and pipeline until submit completion.
class ComputeCommand final
{
public:
    struct CreateInfo
    {
        const vk::raii::Device& device;
        std::uint32_t queueFamily;
        std::shared_ptr<const ComputeProgramState> program;
        panda::compute::ComputeResources resources;
        std::vector<std::shared_ptr<BufferResource>> buffers;
    };

    [[nodiscard]] static auto create(CreateInfo info) -> Result<std::unique_ptr<ComputeCommand>>;
    [[nodiscard]] auto dispatch(std::uint32_t x, std::uint32_t y, std::uint32_t z) -> Result<void>;
    [[nodiscard]] auto setPushConstants(std::span<const std::byte> bytes) -> Result<void>;
    [[nodiscard]] auto end() -> Result<void>;
    [[nodiscard]] auto getCommand() const noexcept -> vk::CommandBuffer;

private:
    ComputeCommand(const vk::raii::Device& device,
                   std::shared_ptr<const ComputeProgramState> program,
                   panda::compute::ComputeResources resources,
                   std::vector<std::shared_ptr<BufferResource>> buffers);
    [[nodiscard]] auto initialize(std::uint32_t queueFamily) -> Result<void>;
    [[nodiscard]] auto createCommandBuffer(std::uint32_t queueFamily) -> Result<void>;
    [[nodiscard]] auto begin() -> Result<void>;
    [[nodiscard]] auto createDescriptorSets() -> Result<void>;
    [[nodiscard]] auto recordBindings() -> Result<void>;
    [[nodiscard]] auto recordMemoryBarrier(vk::PipelineStageFlags2 sourceStage,
                                           vk::AccessFlags2 sourceAccess,
                                           vk::PipelineStageFlags2 destinationStage,
                                           vk::AccessFlags2 destinationAccess) -> Result<void>;

    const vk::raii::Device& _device;
    std::shared_ptr<const ComputeProgramState> _program;
    panda::compute::ComputeResources _resources;
    std::vector<std::shared_ptr<BufferResource>> _buffers;
    vk::raii::DescriptorPool _descriptorPool {nullptr};
    std::vector<vk::raii::DescriptorSet> _descriptorSets;
    vk::raii::CommandPool _commandPool {nullptr};
    vk::raii::CommandBuffer _command {nullptr};
};
}
