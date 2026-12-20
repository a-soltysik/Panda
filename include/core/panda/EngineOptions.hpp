#pragma once

/// @file
/// Vulkan engine creation options.

#include <cstdint>
#include <panda/rendering/TextureFilteringPreset.hpp>
#include <string>

namespace panda
{
/// @brief Options for creating a Vulkan 1.3 engine.
struct EngineOptions
{
    /// Default maximum number of lights accepted by the built-in renderer.
    static constexpr std::uint32_t defaultMaxLights {64};

    /// Whether external Vulkan memory export is unavailable, enabled when supported,
    /// or required on the selected device.
    enum class ExternalMemorySupport : std::uint8_t
    {
        Disabled,
        Optional,
        Required
    };

    /// Presentation policy used by windowed Engines. FIFO is universally supported.
    enum class PresentationMode : std::uint8_t
    {
        /// Wait for vertical blanking and present frames in order without tearing.
        Fifo,
        /// Wait for vertical blanking and replace a queued frame with the newest one.
        Mailbox,
        /// Present without waiting for vertical blanking; tearing may occur.
        Immediate
    };

    /// Name passed to the Vulkan loader; copied during creation.
    std::string applicationName {"Panda"};
    /// Enable the installed Khronos validation layer and route its debug-utils diagnostics
    /// to the Panda logger; failure is reported if the layer or debug-utils extension is absent.
    bool enableValidation {false};
    /// Create an ImGui context and Vulkan renderer for window or offscreen frames. Disabled by default.
    /// A WindowSurface supplies platform input; headless frames have no input events.
    bool enableImGui {false};
    /// Create timestamp query pools and collect paired CPU and GPU frame timings when the selected queue supports them.
    /// Disabled by default to avoid measurement work in contexts that do not need it.
    bool enableFramePerformanceSampling {false};
    /// Maximum lights in one RenderView; zero allows views without direct lighting.
    /// Positive limits must fit the selected device's storage-buffer limits.
    std::uint32_t maxLights {defaultMaxLights};
    /// Requested window presentation mode. Unsupported modes fail Engine creation.
    /// Ignored by headless Engines.
    PresentationMode presentationMode {PresentationMode::Fifo};
    /// External Vulkan memory export support.
    ExternalMemorySupport externalMemorySupport {ExternalMemorySupport::Disabled};
    /// Initial Engine-wide filtering preset for built-in material textures.
    rendering::TextureFilteringPreset textureFilteringPreset {rendering::TextureFilteringPreset::Anisotropic8x};
};
}
