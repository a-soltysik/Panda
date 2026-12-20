#pragma once

/// @file
/// Common Vulkan engine API and device capability diagnostics.

#include <memory>
#include <panda/DeviceInfo.hpp>
#include <panda/EngineOptions.hpp>
#include <panda/Error.hpp>
#include <panda/compute/ComputeManager.hpp>
#include <panda/interop/ExternalBufferManager.hpp>
#include <panda/rendering/OffscreenRenderer.hpp>
#include <panda/rendering/PerformanceManager.hpp>
#include <panda/rendering/SampleCount.hpp>
#include <panda/rendering/TextureFilteringPreset.hpp>
#include <panda/rendering/WindowRenderer.hpp>
#include <panda/resources/ResourceManager.hpp>
#include <panda/submission/SubmissionManager.hpp>
#include <vector>

namespace panda
{
namespace detail
{
class EngineImpl;
}

namespace core::vulkan
{
struct EngineCreateInfo;
}

namespace vulkan
{
class WindowSurface;
}

/// @brief Effective optional facilities of a successfully created Engine.
struct EngineFeatures
{
    /// Whether this Engine owns a window renderer.
    bool windowRenderingEnabled {false};
    /// Whether this Engine created an ImGui context and Vulkan overlay renderer.
    bool imguiEnabled {false};
    /// Whether Vulkan validation was enabled for this Engine.
    bool validationEnabled {false};
    /// GPU timestamp support and whether frame sampling is active.
    rendering::PerformanceCapabilities performance {};
    /// Whether external memory export was enabled.
    bool externalMemoryExportEnabled {false};
    /// Whether external timeline semaphore export was enabled.
    bool externalSemaphoreExportEnabled {false};
};

/// @brief Move-only owner of a Vulkan device and its services.
/// Calls on one Engine must be serialized. A quiescent Engine may move between
/// threads. A borrowed WindowSurface and its native window must outlive a
/// window-enabled Engine; window calls follow that surface's thread requirements.
/// Borrowed service references keep their address when Engine moves, but must not
/// outlive the moved-to Engine. Engine outlives every Buffer, Texture, Mesh,
/// OffscreenTarget and GraphicsProgram owner created from it, including copied handles.
class Engine final
{
public:
    /// @brief Creates a headless Vulkan Engine with common services.
    /// @return A fully initialized owner, or an Error. Creation may allocate and block.
    [[nodiscard]] static auto create(const EngineOptions& options = {}) -> Result<Engine>;

    /// @brief Creates an Engine with a Vulkan window surface.
    /// @param surface Borrowed surface provider and native window; both must outlive the Engine.
    /// @param options Creation options applied to the Engine.
    /// @return A fully initialized owner with window rendering enabled, or an Error.
    /// Surface, device and presentation errors are returned without publishing a partial owner.
    /// Exceptions from the borrowed WindowSurface are returned as BackendFailure.
    /// Creation may allocate and block.
    [[nodiscard]] static auto createWithSurface(const vulkan::WindowSurface& surface, const EngineOptions& options = {})
        -> Result<Engine>;

    Engine(const Engine&) = delete;
    auto operator=(const Engine&) -> Engine& = delete;
    /// @brief Transfers ownership from another Engine.
    /// @param other Engine whose implementation is transferred.
    Engine(Engine&& other) noexcept;
    auto operator=(Engine&&) -> Engine& = delete;
    ~Engine() noexcept;

    /// @brief Reports ownership; safe on a moved-from object.
    [[nodiscard]] auto isValid() const noexcept -> bool;

    /// @brief Copies selected device diagnostics.
    /// @return Device information.
    [[nodiscard]] auto getDeviceInfo() const -> DeviceInfo;

    /// @brief Copies the optional-feature snapshot negotiated during creation.
    /// @return Effective availability for this Engine.
    [[nodiscard]] auto getFeatures() const -> EngineFeatures;

    /// @brief Queries sample counts supported by this Engine's internal HDR and depth attachments.
    /// @return Supported counts, independent of swapchain readiness, or a device capability error.
    [[nodiscard]] auto getSupportedSampleCounts() const -> Result<std::vector<rendering::SampleCount>>;

    /// @brief Returns the Engine-wide texture filtering preset used for subsequent frames.
    [[nodiscard]] auto getTextureFilteringPreset() const -> rendering::TextureFilteringPreset;

    /// @brief Sets the Engine-wide built-in texture filtering preset for subsequent frames.
    /// @return Success or InvalidArgument for an invalid preset.
    [[nodiscard]] auto setTextureFilteringPreset(rendering::TextureFilteringPreset preset) const -> Result<void>;

    /// @brief Borrows this Engine's resource creation operations.
    /// @return A manager that must not outlive Engine. Its address remains stable across moves.
    [[nodiscard]] auto getResourceManager() const -> const resources::ResourceManager&;

    /// @brief Borrows this Engine's upload and completion operations.
    /// @return A manager that must not outlive Engine. Its address remains stable across moves.
    [[nodiscard]] auto getSubmissionManager() const -> const submission::SubmissionManager&;

    /// @brief Borrows this Engine's application-driven Vulkan compute submission operations.
    /// @return A manager that must not outlive Engine. Dispatches use the Engine queue.
    [[nodiscard]] auto getComputeManager() const -> const compute::ComputeManager&;

    /// @brief Borrows this Engine's offscreen renderer.
    /// @return A renderer that can target any compatible OffscreenTarget from this Engine.
    /// Its address remains stable when Engine moves.
    [[nodiscard]] auto getOffscreenRenderer() const -> const rendering::OffscreenRenderer&;

    /// @brief Borrows the active performance-sampling manager.
    /// @return A manager that exposes ready per-frame CPU/GPU samples. Access is a fatal
    /// contract error unless timestamp sampling is enabled; inspect getFeatures() first.
    /// Its address remains stable when Engine moves and it must not outlive Engine.
    [[nodiscard]] auto getPerformanceManager() -> rendering::PerformanceManager&;

    /// @brief Borrows the window renderer.
    /// @return A renderer that remains valid while Engine owns it. Access is a fatal
    /// contract error if Engine was created without a window surface; inspect
    /// getFeatures().windowRenderingEnabled first.
    [[nodiscard]] auto getWindowRenderer() const -> const rendering::WindowRenderer&;

    /// @brief Borrows this Engine's external-buffer creation and handoff operations.
    /// @return A manager whose address remains stable when Engine moves; it must not
    /// outlive Engine. Access is a fatal contract error unless external-memory export
    /// is enabled; inspect getFeatures() first. Handoff additionally requires
    /// externalSemaphoreExportEnabled.
    [[nodiscard]] auto getExternalBufferManager() -> interop::ExternalBufferManager&;

private:
    explicit Engine(core::vulkan::EngineCreateInfo&& resources);
    [[nodiscard]] static auto createInternal(const vulkan::WindowSurface* surface, const EngineOptions& options)
        -> Result<Engine>;

    std::unique_ptr<detail::EngineImpl> _implementation;
};
}
