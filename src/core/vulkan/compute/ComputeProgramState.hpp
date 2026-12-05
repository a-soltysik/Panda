#pragma once

#include <cstdint>
#include <memory>
#include <vector>

#include "vulkan/VulkanHpp.hpp"
#include "vulkan/renderer/ShaderReflection.hpp"

namespace panda::detail
{
struct ComputeProgramState
{
    const vk::raii::Device& device;
    std::vector<core::vulkan::renderer::ShaderDescriptor> descriptors;
    std::uint32_t pushConstantSize {};
    vk::raii::DescriptorSetLayout descriptorSetLayout {nullptr};
    vk::raii::PipelineLayout pipelineLayout {nullptr};
    vk::raii::Pipeline pipeline {nullptr};
};
}
