#pragma once

#include <vulkan/vulkan.hpp>

/// @file
/// GLFW window ownership and event processing.

#include <cstdint>
#include <functional>
#include <glm/ext/vector_uint2.hpp>
#include <glm/vec2.hpp>
#include <memory>
#include <panda/base/Error.hpp>
#include <panda/rendering/FrameResult.hpp>
#include <panda/vulkan/WindowSurface.hpp>
#include <string>
#include <vector>

struct GLFWwindow;

namespace panda::tools
{
class GlfwSession;

/// @brief Move-only owner of a GLFW window without an OpenGL context.
/// Operations, moves and destruction require the main thread, outside callbacks.
/// Panda exclusively manages GLFW initialization, termination and its error callback
/// while windows exist. Do not independently manage GLFW during that time.
class Window final : public WindowSurface
{
public:
    /// @brief Non-owning native window identity, valid only for a live Window.
    using Id = std::uintptr_t;

    /// @brief Framebuffer extent and active time passed to a frame callback.
    struct FrameInfo
    {
        /// Framebuffer width and height in pixels for this frame.
        glm::uvec2 framebufferExtent;
        /// Active seconds since the previous callback; zero on the first frame and after suspension.
        float deltaSeconds {};
    };

    /// @brief Synchronous callback that updates the application and returns its frame result.
    using FrameCallback = std::function<Result<FrameResult>(FrameInfo)>;

    /// @brief Creates a window and shares the GLFW session, or returns an owned error.
    /// @param size Positive content dimensions in screen coordinates, each at most INT_MAX.
    /// @param name Non-null UTF-8, null-terminated title, copied by GLFW before return.
    /// @return A valid owner or validation/initialization/creation failure. May allocate and block.
    [[nodiscard]] static auto create(glm::uvec2 size, const char* name) -> Result<Window>;

    Window(const Window&) = delete;

    auto operator=(const Window&) -> Window& = delete;

    /// @brief Transfers ownership; the source may only be destroyed or queried with isValid().
    Window(Window&& other) noexcept;

    auto operator=(Window&&) -> Window& = delete;

    /// @brief Destroys this window; the last owner terminates GLFW and restores its callback.
    ~Window() noexcept override;

    /// @brief Reports ownership; safe on a moved-from object.
    [[nodiscard]] auto isValid() const noexcept -> bool;

    /// @brief Returns the close-request flag; does not destroy the window.
    /// @return The flag. Moved-from use, wrong-thread use or lost GLFW initialization
    /// is a fatal lifetime-contract violation rather than a recoverable operation error.
    [[nodiscard]] auto shouldClose() const -> bool;

    /// @brief Reports iconification or a zero-sized framebuffer.
    /// @return The state or a backend error, including negative dimensions;
    /// failure is distinct from minimization.
    [[nodiscard]] auto isMinimized() const -> Result<bool>;

    /// @brief Queries current content dimensions in screen coordinates, not framebuffer pixels.
    /// @return Dimensions or a backend error, including negative dimensions;
    /// failure is distinct from a zero extent.
    [[nodiscard]] auto getSize() const -> Result<glm::uvec2>;

    /// @brief Requests positive content dimensions in screen coordinates.
    /// @return Success or a validation/backend error; the framebuffer size may
    /// change later when platform events are processed.
    [[nodiscard]] auto setSize(glm::uvec2 size) -> Result<void>;

    /// @brief Requests iconification or restoration of the native window.
    /// @return Success or a backend error; the platform may apply the state later.
    [[nodiscard]] auto setMinimized(bool minimized) -> Result<void>;

    /// @brief Returns extensions needed to create a Vulkan surface for this window.
    [[nodiscard]] auto getRequiredInstanceExtensions() const -> Result<std::vector<std::string>> override;

    /// @brief Creates a GLFW Vulkan surface and transfers it to the caller.
    [[nodiscard]] auto createSurface(vk::Instance instance) const -> Result<vk::SurfaceKHR> override;

    /// @brief Returns pixel dimensions (x is width, y is height), including zero while minimized.
    [[nodiscard]] auto getFramebufferExtent() const -> Result<glm::uvec2> override;

    /// @brief Non-owning identity valid for this window's lifetime; may be reused later.
    [[nodiscard]] auto getId() const -> Id;

    [[nodiscard]] auto initializeImGuiPlatform(ImGuiContext& context) const -> Result<void> override;
    [[nodiscard]] auto beginImGuiPlatformFrame(ImGuiContext& context) const -> Result<void> override;
    void shutdownImGuiPlatform(ImGuiContext& context) const noexcept override;

    /// @brief Polls events for every GLFW window; callbacks run before return.
    /// @return Success or a GLFW event-processing error.
    [[nodiscard]] auto processInput() const -> Result<void>;

    /// @brief Waits for events; requires a live Panda window and may block indefinitely.
    /// @return Success or a GLFW event-processing error.
    [[nodiscard]] static auto waitForInput() -> Result<void>;

    /// @brief Runs a rendering loop until the window receives a close request.
    /// The first callback and the first callback after suspension receive zero delta time.
    /// @param callback Updates application state using FrameInfo and returns the frame result or an error.
    /// @return Success on close, or the first window/callback error.
    [[nodiscard]] auto runLoop(const FrameCallback& callback) const -> Result<void>;

private:
    Window(GLFWwindow* window, std::shared_ptr<GlfwSession> session) noexcept;

    void checkUsable() const;

    GLFWwindow* _window {nullptr};
    std::shared_ptr<GlfwSession> _session;
    mutable bool _imguiPlatformInitialized {false};
};

}
