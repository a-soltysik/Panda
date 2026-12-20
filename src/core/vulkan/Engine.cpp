// clang-format off
#include <panda/Error.hpp>
#include "VulkanHpp.hpp" // IWYU pragma: keep
// clang-format on

#include <cstdint>
#include <expected>
#include <memory>
#include <panda/DeviceInfo.hpp>
#include <panda/Engine.hpp>
#include <panda/EngineOptions.hpp>
#include <panda/compute/ComputeManager.hpp>
#include <panda/diagnostics/Assert.hpp>
#include <panda/interop/ExternalBufferManager.hpp>
#include <panda/rendering/OffscreenRenderer.hpp>
#include <panda/rendering/PerformanceManager.hpp>
#include <panda/rendering/TextureFilteringPreset.hpp>
#include <panda/rendering/WindowRenderer.hpp>
#include <panda/resources/ResourceManager.hpp>
#include <panda/submission/SubmissionManager.hpp>
#include <panda/vulkan/WindowSurface.hpp>
#include <utility>
#include <vector>

#include "DeviceContext.hpp"
#include "EngineCreateInfo.hpp"
#include "EngineCreation.hpp"
#include "SubmissionQueue.hpp"
#include "compute/ComputeManagerCreateInfo.hpp"
#include "external/ExternalBufferInterop.hpp"
#include "presentation/OffscreenRenderBackend.hpp"
#include "presentation/WindowPresentation.hpp"
#include "resources/memory/MemoryPool.hpp"
#include "upload/UploadManager.hpp"

namespace panda
{
namespace core_vulkan = core::vulkan;

namespace
{
auto isValidTextureFilteringPreset(panda::rendering::TextureFilteringPreset preset) -> bool
{
    switch (preset)
    {
    case panda::rendering::TextureFilteringPreset::Nearest:
    case panda::rendering::TextureFilteringPreset::Bilinear:
    case panda::rendering::TextureFilteringPreset::Trilinear:
    case panda::rendering::TextureFilteringPreset::Anisotropic2x:
    case panda::rendering::TextureFilteringPreset::Anisotropic4x:
    case panda::rendering::TextureFilteringPreset::Anisotropic8x:
    case panda::rendering::TextureFilteringPreset::Anisotropic16x:
        return true;
    }
    return false;
}

}

class detail::EngineImpl
{
public:
    EngineImpl(const EngineImpl&) = delete;
    auto operator=(const EngineImpl&) -> EngineImpl& = delete;
    EngineImpl(EngineImpl&&) = delete;
    auto operator=(EngineImpl&&) -> EngineImpl& = delete;

    explicit EngineImpl(core_vulkan::EngineCreateInfo resources);
    ~EngineImpl() noexcept;

    [[nodiscard]] auto getResourceManager() const noexcept -> const panda::resources::ResourceManager&;
    [[nodiscard]] auto getSubmissionManager() const noexcept -> const panda::submission::SubmissionManager&;
    [[nodiscard]] auto getComputeManager() const noexcept -> const panda::compute::ComputeManager&;
    [[nodiscard]] auto getOffscreenRenderer() const noexcept -> const panda::rendering::OffscreenRenderer&;
    [[nodiscard]] auto getWindowRenderer() const noexcept -> const panda::rendering::WindowRenderer&;
    [[nodiscard]] auto getDeviceInfo() const -> const DeviceInfo&;
    [[nodiscard]] auto getFeatures() const noexcept -> EngineFeatures;
    [[nodiscard]] auto getSupportedSampleCounts() const -> Result<std::vector<panda::rendering::SampleCount>>;
    [[nodiscard]] auto getTextureFilteringPreset() const noexcept -> panda::rendering::TextureFilteringPreset;
    [[nodiscard]] auto setTextureFilteringPreset(panda::rendering::TextureFilteringPreset preset) -> Result<void>;
    [[nodiscard]] auto getPerformanceManager() noexcept -> panda::rendering::PerformanceManager&;
    [[nodiscard]] auto getExternalBufferManager() noexcept -> panda::interop::ExternalBufferManager&;
    void drain();
    void initializeOptionalManagers(std::uint32_t maxLights);

private:
    std::unique_ptr<core_vulkan::DeviceContext> _device;
    std::unique_ptr<core_vulkan::resources::MemoryPool> _memoryPool;
    std::unique_ptr<detail::SubmissionQueue> _submissions;
    std::unique_ptr<core_vulkan::upload::UploadManager> _uploads;
    panda::compute::ComputeManager _computeManager;
    std::unique_ptr<detail::ExternalBufferInterop> _externalInterop;
    std::unique_ptr<detail::PerformanceManagerImpl> _performance;
    std::shared_ptr<panda::rendering::TextureFilteringPreset> _textureFilteringPreset;
    std::unique_ptr<core_vulkan::presentation::OffscreenRenderBackend> _backend;
    std::unique_ptr<core_vulkan::WindowPresentation> _presentation;
    EngineFeatures _features;
    panda::resources::ResourceManager _resourceManager;
    panda::submission::SubmissionManager _submissionManager;
    bool _frameActive {false};
    panda::rendering::OffscreenRenderer _offscreenRenderer;
    std::unique_ptr<panda::rendering::WindowRenderer> _windowRenderer;
    std::unique_ptr<panda::rendering::PerformanceManager> _performanceManager;
    std::unique_ptr<panda::interop::ExternalBufferManager> _externalBufferManager;
};

detail::EngineImpl::EngineImpl(core_vulkan::EngineCreateInfo resources)
    : _device {
          std::move(resources.device)
},
      _memoryPool {std::move(resources.memoryPool)},
      _submissions {std::move(resources.submissions)},
      _uploads {std::move(resources.uploads)},
      _computeManager {core::vulkan::compute::ComputeManagerCreateInfo {.device = _device->device,
                                                                        .pool = *_memoryPool,
                                                                        .submissions = *_submissions,
                                                                        .uploads = *_uploads,
                                                                        .queueFamily = resources.queueFamily}},
      _externalInterop {std::move(resources.externalInterop)}, _performance {std::move(resources.performance)},
      _textureFilteringPreset {std::move(resources.textureFilteringPreset)},
      _backend {std::move(resources.offscreenRenderBackend)}, _presentation {std::move(resources.windowPresentation)},
      _features {resources.features}, _resourceManager {_device->device, *_memoryPool, *_uploads},
      _submissionManager {*_submissions, *_uploads, _computeManager},
      _offscreenRenderer {panda::rendering::OffscreenRenderer::Dependencies {.rendering = *_backend,
                                                                             .pool = *_memoryPool,
                                                                             .uploads = *_uploads,
                                                                             .frameActive = _frameActive,
                                                                             .performance = _performance.get(),
                                                                             .maxLights = resources.maxLights}},
      _externalBufferManager {}
{
    initializeOptionalManagers(resources.maxLights);
}

void detail::EngineImpl::initializeOptionalManagers(std::uint32_t maxLights)
{
    if (_presentation)
    {
        _windowRenderer = std::unique_ptr<panda::rendering::WindowRenderer> {new panda::rendering::WindowRenderer {
            panda::rendering::WindowRenderer::Dependencies {.presentation = *_presentation,
                                                            .rendering = *_backend,
                                                            .pool = *_memoryPool,
                                                            .uploads = *_uploads,
                                                            .frameActive = _frameActive,
                                                            .performance = _performance.get(),
                                                            .maxLights = maxLights}}};
    }
    if (_performance)
    {
        _performanceManager = std::unique_ptr<panda::rendering::PerformanceManager> {
            new panda::rendering::PerformanceManager {*_performance}};
    }
    if (_externalInterop)
    {
        _externalBufferManager = std::unique_ptr<panda::interop::ExternalBufferManager> {
            new panda::interop::ExternalBufferManager {*_externalInterop}};
    }
}

detail::EngineImpl::~EngineImpl() noexcept
{
    expect(!_frameActive, "Cannot destroy Engine while a RenderFrame is active");
    drain();
}

auto detail::EngineImpl::getResourceManager() const noexcept -> const panda::resources::ResourceManager&
{
    return _resourceManager;
}

auto detail::EngineImpl::getSubmissionManager() const noexcept -> const panda::submission::SubmissionManager&
{
    return _submissionManager;
}

auto detail::EngineImpl::getComputeManager() const noexcept -> const panda::compute::ComputeManager&
{
    return _computeManager;
}

auto detail::EngineImpl::getOffscreenRenderer() const noexcept -> const panda::rendering::OffscreenRenderer&
{
    return _offscreenRenderer;
}

auto detail::EngineImpl::getWindowRenderer() const noexcept -> const panda::rendering::WindowRenderer&
{
    return expect(_windowRenderer, "A window renderer requires a windowed Engine");
}

auto detail::EngineImpl::getDeviceInfo() const -> const DeviceInfo&
{
    return _device->info;
}

auto detail::EngineImpl::getFeatures() const noexcept -> EngineFeatures
{
    return _features;
}

auto detail::EngineImpl::getSupportedSampleCounts() const -> Result<std::vector<panda::rendering::SampleCount>>
{
    return _backend->getSupportedSampleCounts();
}

auto detail::EngineImpl::getTextureFilteringPreset() const noexcept -> panda::rendering::TextureFilteringPreset
{
    return *_textureFilteringPreset;
}

auto detail::EngineImpl::setTextureFilteringPreset(panda::rendering::TextureFilteringPreset preset) -> Result<void>
{
    if (!isValidTextureFilteringPreset(preset))
    {
        return std::unexpected {makeError(ErrorCode::InvalidArgument, "Invalid texture filtering preset")};
    }
    *_textureFilteringPreset = preset;
    return {};
}

auto detail::EngineImpl::getPerformanceManager() noexcept -> panda::rendering::PerformanceManager&
{
    return expect(_performanceManager, "Performance sampling is not enabled for this Engine");
}

auto detail::EngineImpl::getExternalBufferManager() noexcept -> panda::interop::ExternalBufferManager&
{
    return expect(_externalBufferManager, "External memory export is not enabled for this Engine");
}

void detail::EngineImpl::drain()
{
    static constexpr auto timeoutNanoseconds = std::uint64_t {10'000'000'000};
    expect(!_uploads->hasActiveBatches(), "Engine destroyed with live upload batches");
    expect(!_computeManager.hasActiveBatches(), "Engine destroyed with live compute batches");
    expect(_uploads->drain(timeoutNanoseconds), "Cannot safely drain upload submissions");
    if (_presentation)
    {
        expect(_presentation->drain(), "Cannot safely drain window presentation");
        _windowRenderer.reset();
        _presentation.reset();
    }
    expect(!_backend->hasActiveReadbackRequest(), "Engine destroyed with an active readback request");
    expect(_backend->drain(), "Cannot safely drain offscreen rendering");
    _backend.reset();
    expect(_computeManager.drain(timeoutNanoseconds), "Cannot safely drain compute submissions");
    if (_externalInterop)
    {
        expect(_externalInterop->drain(timeoutNanoseconds), "Cannot safely drain external handoff submissions");
    }
    expect(_memoryPool->getStats().liveBytes == 0,
           "Engine destroyed with live Buffer, Texture, Mesh or OffscreenTarget owners");
}

Engine::Engine(core_vulkan::EngineCreateInfo&& resources)
    : _implementation {std::make_unique<detail::EngineImpl>(std::move(resources))}
{
}

Engine::Engine(Engine&& other) noexcept = default;

Engine::~Engine() noexcept = default;

auto Engine::isValid() const noexcept -> bool
{
    return _implementation != nullptr;
}

auto Engine::getDeviceInfo() const -> DeviceInfo
{
    return expect(_implementation, "Cannot use a moved-from Engine").getDeviceInfo();
}

auto Engine::getFeatures() const -> EngineFeatures
{
    return expect(_implementation, "Cannot use a moved-from Engine").getFeatures();
}

auto Engine::getSupportedSampleCounts() const -> Result<std::vector<panda::rendering::SampleCount>>
{
    return expect(_implementation, "Cannot use a moved-from Engine").getSupportedSampleCounts();
}

auto Engine::getTextureFilteringPreset() const -> panda::rendering::TextureFilteringPreset
{
    return expect(_implementation, "Cannot use a moved-from Engine").getTextureFilteringPreset();
}

auto Engine::setTextureFilteringPreset(panda::rendering::TextureFilteringPreset preset) const -> Result<void>
{
    return expect(_implementation, "Cannot use a moved-from Engine").setTextureFilteringPreset(preset);
}

auto Engine::getResourceManager() const -> const panda::resources::ResourceManager&
{
    return expect(_implementation, "Cannot use a moved-from Engine").getResourceManager();
}

auto Engine::getSubmissionManager() const -> const panda::submission::SubmissionManager&
{
    return expect(_implementation, "Cannot use a moved-from Engine").getSubmissionManager();
}

auto Engine::getComputeManager() const -> const panda::compute::ComputeManager&
{
    return expect(_implementation, "Cannot use a moved-from Engine").getComputeManager();
}

auto Engine::getOffscreenRenderer() const -> const panda::rendering::OffscreenRenderer&
{
    return expect(_implementation, "Cannot use a moved-from Engine").getOffscreenRenderer();
}

auto Engine::getWindowRenderer() const -> const panda::rendering::WindowRenderer&
{
    return expect(_implementation, "Cannot use a moved-from Engine").getWindowRenderer();
}

auto Engine::getPerformanceManager() -> panda::rendering::PerformanceManager&
{
    return expect(_implementation, "Cannot use a moved-from Engine").getPerformanceManager();
}

auto Engine::getExternalBufferManager() -> panda::interop::ExternalBufferManager&
{
    return expect(_implementation, "Cannot use a moved-from Engine").getExternalBufferManager();
}

auto Engine::create(const EngineOptions& options) -> Result<Engine>
{
    return createInternal(nullptr, options);
}

auto Engine::createWithSurface(const panda::vulkan::WindowSurface& surface, const EngineOptions& options)
    -> Result<Engine>
{
    return createInternal(&surface, options);
}

auto Engine::createInternal(const panda::vulkan::WindowSurface* surface, const EngineOptions& options) -> Result<Engine>
{
    if (!isValidTextureFilteringPreset(options.textureFilteringPreset))
    {
        return std::unexpected {makeError(ErrorCode::InvalidArgument, "Invalid texture filtering preset")};
    }
    auto resources = core::vulkan::engine::createResources(surface, options);
    if (!resources)
    {
        return std::unexpected {resources.error()};
    }
    return Engine {std::move(*resources)};
}

}
