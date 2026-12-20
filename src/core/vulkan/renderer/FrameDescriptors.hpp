#pragma once

#include <cstdint>
#include <map>
#include <panda/rendering/RenderView.hpp>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "renderer/DescriptorSets.hpp"
#include "renderer/ShaderReflection.hpp"

namespace panda::core::vulkan::renderer
{
struct FrameBufferDescriptors;

struct FrameViews
{
    vk::ImageView shadowArray;
    vk::ImageView textureFallback;
    vk::ImageView environmentDepth;
};

[[nodiscard]] auto validateCustomShaderLayouts(const ShaderProgramLayout& camera, const ShaderProgramLayout* shadow)
    -> Result<void>;

struct ReflectedDescriptorBinding
{
    std::uint32_t set {};
    vk::DescriptorSetLayoutBinding layout;
};

class FrameDescriptors final
{
public:
    explicit FrameDescriptors(const vk::raii::Device& device);

    [[nodiscard]] auto initialize(const vk::PhysicalDeviceLimits& limits, std::size_t frames) -> Result<void>;
    [[nodiscard]] auto initializeShadowSampler() -> Result<void>;
    [[nodiscard]] auto initializeEnvironmentSampler() -> Result<void>;
    [[nodiscard]] auto getPipelineLayout() const noexcept -> vk::PipelineLayout;
    [[nodiscard]] auto createApplicationPipelineLayout(std::span<const vk::DescriptorSetLayout> application) const
        -> Result<vk::raii::PipelineLayout>;
    [[nodiscard]] auto getApplicationSetIndex() const noexcept -> std::uint32_t;
    [[nodiscard]] auto getLimits() const noexcept -> const vk::PhysicalDeviceLimits&;
    [[nodiscard]] auto getLayoutBindings() const -> std::vector<vk::DescriptorSetLayoutBinding>;
    [[nodiscard]] auto getFrameDescriptorSetIndex() const noexcept -> std::uint32_t;
    [[nodiscard]] auto getTextureDescriptorSetIndex() const noexcept -> std::uint32_t;
    [[nodiscard]] auto getFrameDescriptorSet(std::size_t index) const -> vk::DescriptorSet;
    [[nodiscard]] auto getShaderDescriptorSchema() const noexcept -> const std::vector<ShaderDescriptor>&;

    [[nodiscard]] auto textureLayout() const noexcept -> vk::DescriptorSetLayout;

    [[nodiscard]] auto materialTextureBindings() const -> std::vector<vk::DescriptorSetLayoutBinding>;
    void write(std::size_t index,
               const FrameBufferDescriptors& buffers,
               FrameViews views,
               const panda::rendering::RenderView& view);

private:
    void writeEnvironment(vk::DescriptorSet descriptorSet, const panda::rendering::RenderView& view);
    [[nodiscard]] auto reflectShaderBindings(std::uint32_t maxSets) -> Result<void>;
    [[nodiscard]] auto createLayout(std::uint32_t set) const -> Result<vk::DescriptorSetLayout>;
    [[nodiscard]] auto descriptorSetLayouts() -> Result<std::vector<vk::DescriptorSetLayout>>;
    [[nodiscard]] auto initializePipelineLayout() -> Result<void>;
    [[nodiscard]] auto shaderBinding(std::string_view name) const -> const ReflectedDescriptorBinding&;
    [[nodiscard]] auto frameDescriptorWrites(std::size_t index,
                                             const FrameBufferDescriptors& buffers,
                                             const vk::DescriptorImageInfo& shadowImageInfo) const
        -> std::vector<vk::WriteDescriptorSet>;

    const vk::raii::Device& _device;
    vk::raii::DescriptorSetLayout _descriptorSetLayout {nullptr};
    vk::raii::DescriptorSetLayout _textureDescriptorSetLayout {nullptr};
    std::vector<vk::raii::DescriptorSetLayout> _emptyDescriptorSetLayouts;
    std::vector<vk::DescriptorSetLayout> _pipelineSetLayouts;
    vk::PhysicalDeviceLimits _limits {};
    vk::raii::PipelineLayout _pipelineLayout {nullptr};
    std::map<std::string, ReflectedDescriptorBinding, std::less<>> _shaderBindings;
    std::vector<ShaderDescriptor> _shaderDescriptorSchema;
    vk::PushConstantRange _pushConstantRange;
    std::uint32_t _frameDescriptorSetIndex {};
    std::uint32_t _textureDescriptorSetIndex {};
    vk::raii::Sampler _shadowSampler {nullptr};
    vk::raii::Sampler _environmentSampler {nullptr};
    DescriptorSets _descriptors;
};
}
