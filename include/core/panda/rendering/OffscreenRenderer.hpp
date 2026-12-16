#pragma once

/// @file
/// Engine-owned renderer for explicit offscreen targets.

#include <cstddef>
#include <cstdint>
#include <optional>
#include <panda/base/Error.hpp>             // IWYU pragma: export
#include <panda/rendering/FrameResult.hpp>  // IWYU pragma: export
#include <panda/rendering/RenderFrame.hpp>  // IWYU pragma: export
#include <panda/rendering/RenderView.hpp>   // IWYU pragma: export
#include <panda/rendering/SampleCount.hpp>
#include <panda/resources/OffscreenTarget.hpp>   // IWYU pragma: export
#include <panda/submission/CompletionPoint.hpp>  // IWYU pragma: export
#include <vector>

namespace panda
{
namespace core::vulkan
{
namespace presentation
{
class OffscreenRenderBackend;
}

namespace resources
{
class MemoryPool;
}

namespace upload
{
class UploadManager;
}
}

namespace detail
{
class PerformanceManagerImpl;
}

/// @brief Renders views to an explicit offscreen target.
/// This facade is borrowed from Engine and must not outlive it. Its address remains
/// stable when Engine moves. Calls are serialized with other operations on the
/// owning Engine. Targets may vary between calls.
class OffscreenRenderer final
{
public:
    OffscreenRenderer(const OffscreenRenderer&) = delete;
    auto operator=(const OffscreenRenderer&) -> OffscreenRenderer& = delete;
    OffscreenRenderer(OffscreenRenderer&&) = delete;
    auto operator=(OffscreenRenderer&&) -> OffscreenRenderer& = delete;
    ~OffscreenRenderer() = default;

    /// @brief Queries mesh sample counts supported for offscreen rendering and window capture.
    /// @return Supported counts for the RGBA8 sRGB target format, or an error.
    [[nodiscard]] auto getSupportedSampleCounts() const -> Result<std::vector<SampleCount>>;

    /// @brief Begins an offscreen output frame and optional ImGui frame for the target extent.
    [[nodiscard]] auto beginFrame(const OffscreenTarget& target) const -> Result<RenderFrame>;

    /// @brief Copies a rendered target into tightly packed top-to-bottom RGBA bytes and waits for the copy.
    /// @param target Target whose latest completed render is copied; it must belong to this Engine.
    /// @param completion An Engine completion point covering the target's latest render.
    /// @return RGBA8 pixels; RGB is sRGB encoded and alpha is linear UNORM.
    /// Returns InvalidArgument for a foreign target, stale/foreign completion point or target not yet rendered.
    [[nodiscard]] auto readPixels(const OffscreenTarget& target, CompletionPoint completion) const
        -> Result<ImageReadback>;

private:
    friend class Engine;
    friend class RenderFrame;

    struct Dependencies final
    {
        core::vulkan::presentation::OffscreenRenderBackend& rendering;
        core::vulkan::resources::MemoryPool& pool;
        core::vulkan::upload::UploadManager& uploads;
        bool& frameActive;
        detail::PerformanceManagerImpl* performance;
        std::uint32_t maxLights;
    };

    explicit OffscreenRenderer(Dependencies dependencies) noexcept;
    [[nodiscard]] auto getImGuiContext() const noexcept -> ImGuiContext*;
    [[nodiscard]] auto finishImGuiFrame() const -> Result<void>;
    void discardImGuiFrame() const noexcept;
    void discardImGuiDrawData() const noexcept;
    [[nodiscard]] auto renderFrame(const RenderView& view, const OffscreenTarget& target) const -> Result<FrameResult>;
    [[nodiscard]] auto renderWithUploads(const RenderView& view,
                                         const OffscreenTarget& target,
                                         std::optional<std::size_t>& submittedPerformanceSlot) const
        -> Result<FrameResult>;

    core::vulkan::presentation::OffscreenRenderBackend& _rendering;
    core::vulkan::resources::MemoryPool& _pool;
    core::vulkan::upload::UploadManager& _uploads;
    bool& _frameActive;
    detail::PerformanceManagerImpl* _performance;
    std::uint32_t _maxLights;
};
}
