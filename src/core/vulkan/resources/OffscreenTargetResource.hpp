#pragma once

#include <cstdint>
#include <memory>
#include <panda/Error.hpp>
#include <panda/rendering/OffscreenTarget.hpp>

#include "VulkanHpp.hpp"
#include "resources/TextureResource.hpp"
#include "resources/memory/MemoryPool.hpp"

namespace panda::detail
{
class OffscreenTargetResource final
{
public:
    static constexpr auto colorFormat = vk::Format::eR8G8B8A8Srgb;

    [[nodiscard]] static auto getResource(const panda::rendering::OffscreenTarget& target)
        -> const std::shared_ptr<OffscreenTargetResource>&;
    [[nodiscard]] static auto create(const vk::raii::Device& device,
                                     core::vulkan::resources::MemoryPool& pool,
                                     const panda::rendering::OffscreenTargetDesc& description)
        -> Result<std::shared_ptr<OffscreenTargetResource>>;
    [[nodiscard]] auto getExtent() const noexcept -> vk::Extent2D;
    [[nodiscard]] auto getFormat() const noexcept -> vk::Format;
    [[nodiscard]] auto getImage() const noexcept -> vk::Image;
    [[nodiscard]] auto getImageView() const noexcept -> vk::ImageView;
    [[nodiscard]] auto belongsTo(const core::vulkan::resources::MemoryPool& pool) const -> bool;
    [[nodiscard]] auto getLastRenderCompletion() const noexcept -> std::uint64_t;
    [[nodiscard]] auto isInitialized() const noexcept -> bool;
    void markRendered(std::uint64_t completion) noexcept;

private:
    explicit OffscreenTargetResource(std::shared_ptr<TextureResource> color) noexcept;

    std::shared_ptr<TextureResource> _color;
    std::uint64_t _lastRenderCompletion {0};
};
}
