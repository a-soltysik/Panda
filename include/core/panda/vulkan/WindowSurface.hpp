#pragma once

#include <vulkan/vulkan.hpp>

/// @file
/// Window-system boundary used by the Vulkan context.

#include <glm/vec2.hpp>
#include <panda/Error.hpp>
#include <string>
#include <vector>

struct ImGuiContext;

namespace panda::vulkan
{

/// @brief Window-system operations borrowed by a windowed Engine.
/// Calls follow the implementation's thread requirements, outside callbacks.
/// The object and its native window must outlive every Engine created from it.
/// Exceptions thrown by operations called from Engine are converted to BackendFailure.
class WindowSurface
{
public:
    WindowSurface() = default;
    WindowSurface(const WindowSurface&) = delete;
    auto operator=(const WindowSurface&) -> WindowSurface& = delete;
    WindowSurface(WindowSurface&&) = delete;
    auto operator=(WindowSurface&&) -> WindowSurface& = delete;
    virtual ~WindowSurface() = default;

    /// @brief Lists required Vulkan instance extensions with owned names.
    /// @return Extension names or a window-system failure. The list must include
    /// VK_KHR_surface and the platform surface extension.
    [[nodiscard]] virtual auto getRequiredInstanceExtensions() const -> Result<std::vector<std::string>> = 0;

    /// @brief Creates a surface for a live instance and transfers its ownership.
    /// @param instance Instance supplied by Engine; valid only during this call.
    /// @return A surface destroyed by Engine or a native failure.
    [[nodiscard]] virtual auto createSurface(vk::Instance instance) const -> Result<vk::SurfaceKHR> = 0;

    /// @brief Queries the actual framebuffer size, including zero while minimized.
    /// @return Pixel extent with x as width and y as height, or a window-system failure.
    [[nodiscard]] virtual auto getFramebufferExtent() const -> Result<glm::uvec2> = 0;

    /// @brief Initializes this surface's optional ImGui platform backend.
    /// The default accepts Engine-owned ImGui with application-managed input.
    [[nodiscard]] virtual auto initializeImGuiPlatform(ImGuiContext& context) const -> Result<void>
    {
        static_cast<void>(context);
        return {};
    }

    /// @brief Updates platform input and display metrics before ImGui::NewFrame().
    [[nodiscard]] virtual auto beginImGuiPlatformFrame(ImGuiContext& context) const -> Result<void>
    {
        static_cast<void>(context);
        return {};
    }

    /// @brief Releases the optional platform backend before Engine destroys its ImGui context.
    virtual void shutdownImGuiPlatform(ImGuiContext& context) const noexcept
    {
        static_cast<void>(context);
    }
};

}
