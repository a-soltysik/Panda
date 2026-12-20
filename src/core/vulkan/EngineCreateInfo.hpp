#pragma once

#include <cstdint>
#include <memory>
#include <panda/Engine.hpp>
#include <panda/rendering/TextureFilteringPreset.hpp>

#include "DeviceContext.hpp"
#include "SubmissionQueue.hpp"
#include "external/ExternalBufferInterop.hpp"
#include "performance/PerformanceManagerImpl.hpp"
#include "presentation/OffscreenRenderBackend.hpp"
#include "presentation/WindowPresentation.hpp"
#include "resources/memory/MemoryPool.hpp"
#include "upload/UploadManager.hpp"

namespace panda::core::vulkan
{
struct EngineCreateInfo
{
    std::unique_ptr<DeviceContext> device;
    std::unique_ptr<resources::MemoryPool> memoryPool;
    std::unique_ptr<::panda::detail::SubmissionQueue> submissions;
    std::unique_ptr<upload::UploadManager> uploads;
    std::uint32_t queueFamily {};
    std::unique_ptr<::panda::detail::ExternalBufferInterop> externalInterop;
    std::unique_ptr<::panda::detail::PerformanceManagerImpl> performance;
    std::shared_ptr<presentation::GuiOverlay> guiOverlay;
    std::unique_ptr<presentation::OffscreenRenderBackend> offscreenRenderBackend;
    std::unique_ptr<WindowPresentation> windowPresentation;
    std::shared_ptr<panda::rendering::TextureFilteringPreset> textureFilteringPreset {
        std::make_shared<panda::rendering::TextureFilteringPreset>(
            panda::rendering::TextureFilteringPreset::Anisotropic8x)};
    std::uint32_t maxLights {};
    EngineFeatures features;
};
}
