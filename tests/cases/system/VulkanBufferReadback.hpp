#pragma once

// clang-format off
#include "VulkanHpp.hpp" // IWYU pragma: keep
#include <vulkan/vulkan.hpp>
// clang-format on

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <panda/Engine.hpp>
#include <panda/Error.hpp>
#include <panda/resources/Buffer.hpp>
#include <vector>

namespace panda::test
{
class VulkanBufferReadback final
{
public:
    [[nodiscard]] static auto create(const Engine& context,
                                     const panda::resources::Buffer& source,
                                     std::uint64_t sourceOffset = 0,
                                     std::uint64_t copySize = 4,
                                     std::size_t copyCount = 2) -> Result<std::unique_ptr<VulkanBufferReadback>>;
    ~VulkanBufferReadback();
    VulkanBufferReadback(const VulkanBufferReadback&) = delete;
    auto operator=(const VulkanBufferReadback&) -> VulkanBufferReadback& = delete;
    VulkanBufferReadback(VulkanBufferReadback&&) = delete;
    auto operator=(VulkanBufferReadback&&) -> VulkanBufferReadback& = delete;
    [[nodiscard]] auto submitCopy() -> Result<void>;
    [[nodiscard]] auto read() -> Result<std::array<std::byte, 8>>;
    [[nodiscard]] auto readBytes() -> Result<std::vector<std::byte>>;

private:
    VulkanBufferReadback(panda::resources::Buffer source,
                         std::shared_ptr<detail::BufferResource> destination,
                         std::uint64_t sourceOffset,
                         std::uint64_t copySize,
                         std::size_t copyCount);
    [[nodiscard]] auto initialize(std::uint32_t family) -> Result<void>;
    [[nodiscard]] auto record(vk::CommandBuffer command) const -> Result<void>;
    void recordCopy(vk::CommandBuffer command) const;
    [[nodiscard]] auto wait() const -> Result<void>;

    panda::resources::Buffer _source;
    std::shared_ptr<detail::BufferResource> _destination;
    vk::Device _device;
    vk::Queue _queue;
    vk::CommandPool _pool;
    std::array<vk::CommandBuffer, 2> _commands {};
    std::array<vk::Fence, 2> _fences {};
    std::uint64_t _sourceOffset;
    std::uint64_t _copySize;
    std::size_t _copyCount;
    std::size_t _submitted {0};
};
}
