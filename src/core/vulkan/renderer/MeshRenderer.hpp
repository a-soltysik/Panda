#pragma once

// clang-format off
#include "VulkanHpp.hpp" // IWYU pragma: keep
#include <vulkan/vulkan.hpp>
// clang-format on

#include <cstddef>
#include <cstdint>
#include <expected>
#include <glm/ext/vector_float3.hpp>
#include <memory>
#include <optional>
#include <panda/Error.hpp>
#include <panda/rendering/RenderView.hpp>
#include <panda/rendering/SampleCount.hpp>
#include <panda/rendering/TextureFilteringPreset.hpp>
#include <vector>

#include "renderer/ApplicationShaderBindings.hpp"
#include "renderer/FrameBindings.hpp"
#include "renderer/MeshPipelineCache.hpp"
#include "renderer/RenderAttachments.hpp"
#include "renderer/ShaderData.hpp"
#include "resources/memory/MemoryPool.hpp"

namespace panda::detail
{
class TextureResource;
class PerformanceManagerImpl;
}

namespace panda::core::vulkan::renderer
{
[[nodiscard]] auto makeClearColor(vk::Format format, glm::vec3 color) -> vk::ClearColorValue;
[[nodiscard]] auto makeToneMappedClearColor(vk::Format format, glm::vec3 color) -> vk::ClearColorValue;

struct MeshRendererCreateInfo
{
    vk::PhysicalDevice physicalDevice;
    const vk::raii::Device& device;
    resources::MemoryPool& pool;
    ::panda::detail::PerformanceManagerImpl* performance;
    vk::Extent2D extent;
    vk::Format colorFormat;
    std::size_t frameCount;
    std::uint32_t maxLights;
    std::shared_ptr<panda::rendering::TextureFilteringPreset> textureFilteringPreset;
    panda::rendering::SampleCount requestedSampleCount {panda::rendering::SampleCount::Four};
};

class MeshRenderer final
{
public:
    [[nodiscard]] static auto create(const MeshRendererCreateInfo& info)
        -> std::expected<std::unique_ptr<MeshRenderer>, Error>;

    MeshRenderer(const MeshRenderer&) = delete;
    auto operator=(const MeshRenderer&) -> MeshRenderer& = delete;
    MeshRenderer(MeshRenderer&&) = delete;
    auto operator=(MeshRenderer&&) -> MeshRenderer& = delete;
    ~MeshRenderer();

    [[nodiscard]] auto resize(vk::Extent2D extent,
                              vk::Format colorFormat,
                              panda::rendering::SampleCount requestedSampleCount = panda::rendering::SampleCount::Four)
        -> std::expected<void, Error>;
    [[nodiscard]] auto getOutputDescription() const noexcept -> const OutputDescription&;
    [[nodiscard]] auto updateFrame(std::size_t frameIndex, const panda::rendering::RenderView& view)
        -> std::expected<void, Error>;
    [[nodiscard]] auto getSampleCount() const noexcept -> vk::SampleCountFlagBits;
    [[nodiscard]] auto getEffectiveAnisotropy(panda::rendering::TextureFilteringPreset preset) const noexcept -> float;
    [[nodiscard]] auto getResolvedColorView(std::size_t frameIndex) const -> vk::ImageView;
    void record(vk::CommandBuffer command,
                std::size_t frameIndex,
                const panda::rendering::RenderView& view,
                std::size_t performanceSlot);
    void markSubmitted(std::size_t frameIndex) noexcept;

private:
    struct FrameDescriptorBinding
    {
        std::size_t frameIndex;
        std::uint32_t shadowViewOffset;
    };

    struct BlendDraw
    {
        const panda::rendering::MeshDraw* draw {};
        std::uint32_t materialIndex {};
        float cameraDepth {};
        std::size_t drawIndex {};
    };

    struct DrawPass
    {
        bool shadowPass {false};
        std::uint32_t materialIndex {};
        bool hasEnvironment {false};
        std::size_t drawIndex {};
    };

    explicit MeshRenderer(const MeshRendererCreateInfo& info);

    [[nodiscard]] auto pipelineCache() -> MeshPipelineCache&;
    [[nodiscard]] auto pipelineCache() const -> const MeshPipelineCache&;
    [[nodiscard]] auto initialize(const MeshRendererCreateInfo& info) -> std::expected<void, Error>;
    [[nodiscard]] auto initializeAttachments(const MeshRendererCreateInfo& info) -> std::expected<void, Error>;
    [[nodiscard]] auto initializeBindingsAndPipeline() -> std::expected<void, Error>;
    [[nodiscard]] auto updateFrameBindings(std::size_t frameIndex, const panda::rendering::RenderView& view)
        -> std::expected<void, Error>;
    void recordShadowPass(vk::CommandBuffer command, std::size_t frameIndex, const panda::rendering::RenderView& view);
    void recordShadowLayer(vk::CommandBuffer command,
                           std::size_t frameIndex,
                           const panda::rendering::RenderView& view,
                           std::uint32_t layer);
    void recordShadowView(vk::CommandBuffer command,
                          std::size_t frameIndex,
                          const panda::rendering::RenderView& view,
                          std::size_t shadowViewIndex);
    void recordEnvironmentDepthPass(vk::CommandBuffer command,
                                    std::size_t frameIndex,
                                    const panda::rendering::RenderView& view);
    void recordColorPass(vk::CommandBuffer command, std::size_t frameIndex, const panda::rendering::RenderView& view);
    void recordMeshColorDraws(vk::CommandBuffer command,
                              std::size_t frameIndex,
                              const panda::rendering::RenderView& view);
    void recordProceduralColorDraws(vk::CommandBuffer command,
                                    std::size_t frameIndex,
                                    const panda::rendering::RenderView& view);
    void recordBlendedDraws(vk::CommandBuffer command, std::size_t frameIndex, bool hasEnvironment);
    void recordAttachments(vk::CommandBuffer command,
                           vk::ImageView outputView,
                           std::size_t frameIndex,
                           glm::vec3 backgroundColor) const;
    static void recordDepthAttachment(vk::CommandBuffer command, vk::ImageView depthView, vk::Extent2D extent);
    static void setViewportAndScissor(vk::CommandBuffer command, vk::Extent2D extent, vk::Offset2D offset = {});
    void bindFrameDescriptorSet(vk::CommandBuffer command, FrameDescriptorBinding binding) const;
    void bindTextureDescriptors(vk::CommandBuffer command,
                                std::size_t frameIndex,
                                const panda::rendering::MeshDraw& draw,
                                const DrawPass& pass) const;
    void bindApplicationDrawResources(vk::CommandBuffer command,
                                      std::size_t frameIndex,
                                      const panda::rendering::MeshDraw& draw,
                                      const DrawPass& pass) const;
    void recordDraw(vk::CommandBuffer command,
                    std::size_t frameIndex,
                    const panda::rendering::MeshDraw& draw,
                    const DrawPass& pass) const;
    void recordCustomShaderMeshDraw(vk::CommandBuffer command,
                                    const panda::rendering::MeshDraw& draw,
                                    const DrawPass& pass) const;
    void recordInstancedMeshDraw(vk::CommandBuffer command,
                                 std::size_t frameIndex,
                                 const panda::rendering::MeshDraw& draw,
                                 const DrawPass& pass) const;
    void recordProceduralDraw(vk::CommandBuffer command,
                              std::size_t frameIndex,
                              const panda::rendering::ProceduralDraw& draw,
                              std::size_t applicationDrawIndex) const;
    void recordProceduralShadowDraw(vk::CommandBuffer command,
                                    std::size_t frameIndex,
                                    const panda::rendering::ProceduralDraw& draw,
                                    std::size_t applicationDrawIndex) const;
    static void recordMeshDraw(vk::CommandBuffer command,
                               const ::panda::detail::MeshResource& mesh,
                               std::uint32_t instanceCount,
                               std::uint32_t firstInstance);

    vk::PhysicalDevice _physicalDevice;
    const vk::raii::Device& _device;
    resources::MemoryPool& _pool;
    ::panda::detail::PerformanceManagerImpl* _performance;
    std::size_t _frameCount;
    std::uint32_t _maxLights;
    std::shared_ptr<panda::rendering::TextureFilteringPreset> _textureFilteringPreset;
    std::unique_ptr<RenderAttachments> _attachments;
    std::unique_ptr<FrameBindings> _bindings;
    std::optional<ApplicationShaderBindings> _applicationBindings;
    std::optional<MeshPipelineCache> _pipelineCache;
    std::vector<BlendDraw> _blendDraws;
    std::vector<std::uint8_t> _environmentDepthRecorded;
};
}
