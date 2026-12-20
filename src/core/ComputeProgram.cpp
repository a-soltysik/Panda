// clang-format off
#include "vulkan/VulkanHpp.hpp" // IWYU pragma: keep
// clang-format on

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <format>
#include <functional>
#include <iterator>
#include <memory>
#include <panda/Error.hpp>
#include <panda/compute/ComputeProgram.hpp>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>
#include <vulkan/vulkan.hpp>

#include "ResourceId.hpp"
#include "vulkan/VulkanError.hpp"
#include "vulkan/compute/ComputeProgramState.hpp"
#include "vulkan/renderer/ShaderReflection.hpp"

namespace panda::compute
{
namespace
{
namespace renderer = core::vulkan::renderer;
namespace vulkan_detail = core::vulkan::detail;

auto validateComputeDescriptors(const renderer::ShaderReflection& reflection, std::string_view label) -> Result<void>
{
    for (const auto& descriptor : reflection.descriptors)
    {
        if (descriptor.kind != renderer::ShaderDescriptorKind::StorageBuffer)
        {
            return std::unexpected {
                makeError(ErrorCode::Unsupported, "Compute program supports storage-buffer descriptors only")};
        }
        if (descriptor.set != 0 || descriptor.count != 1 || descriptor.name.empty())
        {
            return std::unexpected {
                makeError(ErrorCode::Unsupported,
                          std::format("Compute shader '{}' uses an unsupported descriptor layout", label))};
        }
    }
    return {};
}

auto validateComputePushConstants(const renderer::ShaderReflection& reflection,
                                  std::uint32_t maximumSize,
                                  std::string_view label) -> Result<void>
{
    if (reflection.pushConstantBlocks.empty())
    {
        return {};
    }
    if (reflection.pushConstantBlocks.size() != 1)
    {
        return std::unexpected {makeError(ErrorCode::Unsupported, "Compute program supports one push-constant block")};
    }
    const auto& block = reflection.pushConstantBlocks.front();
    if (block.offset != 0 || block.size == 0 || block.size % 4 != 0 || block.size > maximumSize)
    {
        return std::unexpected {
            makeError(ErrorCode::Unsupported,
                      std::format("Compute shader '{}' has an unsupported push-constant range", label))};
    }
    return {};
}

auto createComputeDescriptorSetLayout(const vk::raii::Device& device, const renderer::ShaderReflection& reflection)
    -> Result<vk::raii::DescriptorSetLayout>
{
    auto bindings = std::vector<vk::DescriptorSetLayoutBinding> {};
    std::ranges::transform(reflection.descriptors, std::back_inserter(bindings), [](const auto& descriptor) {
        return vk::DescriptorSetLayoutBinding {.binding = descriptor.binding,
                                               .descriptorType = vk::DescriptorType::eStorageBuffer,
                                               .descriptorCount = 1,
                                               .stageFlags = vk::ShaderStageFlagBits::eCompute};
    });
    std::ranges::sort(bindings, {}, &vk::DescriptorSetLayoutBinding::binding);
    const auto setInfo = vk::DescriptorSetLayoutCreateInfo {.bindingCount = static_cast<std::uint32_t>(bindings.size()),
                                                            .pBindings = bindings.data()};
    return vulkan_detail::checkedCreation(device.createDescriptorSetLayout(setInfo));
}

auto createComputePipelineLayout(const vk::raii::Device& device,
                                 const vk::raii::DescriptorSetLayout& descriptorSetLayout,
                                 const renderer::ShaderReflection& reflection) -> Result<vk::raii::PipelineLayout>
{
    auto pushConstantRanges = std::vector<vk::PushConstantRange> {};
    if (!reflection.pushConstantBlocks.empty())
    {
        const auto& block = reflection.pushConstantBlocks.front();
        pushConstantRanges.push_back(
            {.stageFlags = vk::ShaderStageFlagBits::eCompute, .offset = block.offset, .size = block.size});
    }
    const auto setLayoutHandle = *descriptorSetLayout;
    return vulkan_detail::checkedCreation(device.createPipelineLayout(
        vk::PipelineLayoutCreateInfo {.setLayoutCount = 1,
                                      .pSetLayouts = &setLayoutHandle,
                                      .pushConstantRangeCount = static_cast<std::uint32_t>(pushConstantRanges.size()),
                                      .pPushConstantRanges = pushConstantRanges.data()}));
}

auto createComputePipeline(const vk::raii::Device& device,
                           const vk::raii::PipelineLayout& pipelineLayout,
                           std::span<const std::uint32_t> words) -> Result<vk::raii::Pipeline>
{
    auto shaderModule = vulkan_detail::createShaderModule(device, words);
    if (!shaderModule)
    {
        return std::unexpected {shaderModule.error()};
    }
    const auto stage = vk::PipelineShaderStageCreateInfo {.stage = vk::ShaderStageFlagBits::eCompute,
                                                          .module = **shaderModule,
                                                          .pName = "main"};
    return vulkan_detail::checkedCreation(
        device.createComputePipeline(nullptr,
                                     vk::ComputePipelineCreateInfo {.stage = stage, .layout = *pipelineLayout}));
}

auto createProgramState(const vk::raii::Device& device,
                        std::span<const std::uint32_t> words,
                        const renderer::ShaderReflection& reflection)
    -> Result<std::shared_ptr<const detail::ComputeProgramState>>
{
    auto descriptorSetLayout = createComputeDescriptorSetLayout(device, reflection);
    if (!descriptorSetLayout)
    {
        return std::unexpected {descriptorSetLayout.error()};
    }
    auto pipelineLayout = createComputePipelineLayout(device, *descriptorSetLayout, reflection);
    if (!pipelineLayout)
    {
        return std::unexpected {pipelineLayout.error()};
    }
    auto pipeline = createComputePipeline(device, *pipelineLayout, words);
    if (!pipeline)
    {
        return std::unexpected {pipeline.error()};
    }
    auto state = std::make_shared<detail::ComputeProgramState>(detail::ComputeProgramState {
        .device = device,
        .descriptors = reflection.descriptors,
        .pushConstantSize = reflection.pushConstantBlocks.empty() ? 0U : reflection.pushConstantBlocks.front().size,
        .descriptorSetLayout = std::move(*descriptorSetLayout),
        .pipelineLayout = std::move(*pipelineLayout),
        .pipeline = std::move(*pipeline)});
    return std::shared_ptr<const detail::ComputeProgramState> {std::move(state)};
}
}

auto ComputeProgram::create(const vk::raii::Device& device,
                            std::uint32_t maxPushConstantsSize,
                            const ComputeProgramDesc& description) -> Result<ComputeProgram>
{
    const auto& compute = description.compute;
    auto reflection = renderer::reflectShader(compute.words, renderer::ShaderStage::Compute, compute.label);
    if (!reflection)
    {
        return std::unexpected {reflection.error()};
    }
    if (const auto valid = validateComputePushConstants(*reflection, maxPushConstantsSize, compute.label); !valid)
    {
        return std::unexpected {valid.error()};
    }
    if (const auto valid = validateComputeDescriptors(*reflection, compute.label); !valid)
    {
        return std::unexpected {valid.error()};
    }
    return createProgramState(device, compute.words, *reflection).transform([](auto state) {
        return ComputeProgram {std::move(state)};
    });
}

ComputeProgram::ComputeProgram(std::shared_ptr<const detail::ComputeProgramState> state)
    : _state {std::move(state)},
      _id {detail::allocateResourceId()}
{
}

auto ComputeProgram::snapshot() const noexcept -> std::shared_ptr<const detail::ComputeProgramState>
{
    return _state;
}

auto ComputeProgram::isValid() const noexcept -> bool
{
    return _state != nullptr;
}

auto ComputeProgram::getId() const noexcept -> std::uint64_t
{
    return isValid() ? _id : 0;
}

auto ComputeProgram::operator==(const ComputeProgram& other) const noexcept -> bool
{
    return _state == other._state;
}
}

namespace std
{
auto hash<panda::compute::ComputeProgram>::operator()(const panda::compute::ComputeProgram& program) const noexcept
    -> std::size_t
{
    return hash<const void*> {}(program._state.get());
}
}
