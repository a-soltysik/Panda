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
#include <panda/base/StrongAlias.hpp>
#include <panda/vulkan/WindowSurface.hpp>
#include <string>
#include <vector>

struct GLFWwindow;

namespace panda::tools
{
class GlfwSession;

namespace detail
{
struct WindowIdTag;
}

/// @brief Move-only owner of a GLFW window without an OpenGL context.
/// Operations, moves and destruction require the main thread, outside callbacks.
/// Panda exclusively manages GLFW initialization, termination and its error callback
/// while windows exist. Do not independently manage GLFW during that time.
class Window final : public WindowSurface
{
public:
    /// @brief Non-owning native window identity, valid only for a live Window; the backend may reuse it later.
    using Id = StrongAlias<std::uintptr_t, detail::WindowIdTag>;

    /// @brief Framebuffer extent and active time passed to a frame callback.
    struct FrameInfo
    {
        /// Framebuffer width and height in pixels for this frame.
        glm::uvec2 framebufferExtent;
        /// Active seconds since the previous callback; zero on the first frame and after suspension.
        float deltaSeconds {};
    };

    /// @brief Action for the next event-loop iteration.
    enum class LoopAction : std::uint8_t
    {
        /// Poll events and invoke the callback again when the framebuffer is usable.
        Continue,
        /// Wait for an event before invoking the callback again.
        WaitForEvents,
        /// Exit the loop successfully.
        Stop,
    };

    /// @brief Synchronous, non-stored callback that updates application state and selects the next loop action.
    using FrameCallback = std::function<Result<LoopAction>(FrameInfo)>;

    /// @brief Creates a window and shares the GLFW session, or returns an owned error.
    /// @param size Positive content dimensions in screen coordinates, each at most INT_MAX.
    /// @param name Non-null UTF-8, null-terminated title, copied by GLFW before return.
    /// @return A valid owner or validation/initialization/creation failure. May allocate and block.
    [[nodiscard]] static auto create(glm::uvec2 size, const char* name) -> Result<Window>;

    Window(const Window&) = delete;

    auto operator=(const Window&) -> Window& = delete;

    /// @brief Transfers ownership; the source becomes invalid.
    Window(Window&& other) noexcept;

    auto operator=(Window&&) -> Window& = delete;

    /// @brief Destroys this window; the last owner terminates GLFW and restores its callback.
    ~Window() noexcept override;

    /// @brief Reports ownership; safe on a moved-from object.
    [[nodiscard]] auto isValid() const noexcept -> bool;

    /// @brief Returns the close-request flag; does not destroy the window.
    /// @return The flag or a GLFW backend error. Wrong-thread use returns InvalidArgument;
    /// lost GLFW initialization is a fatal invariant violation.
    [[nodiscard]] auto shouldClose() const -> Result<bool>;

    /// @brief Reports whether the native window is iconified.
    /// @return The iconification state or a backend error.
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

    /// @brief Non-owning identity valid for this window's lifetime; the backend may reuse it later.
    [[nodiscard]] auto getId() const -> Id;

    [[nodiscard]] auto initializeImGuiPlatform(ImGuiContext& context) const -> Result<void> override;
    [[nodiscard]] auto beginImGuiPlatformFrame(ImGuiContext& context) const -> Result<void> override;
    void shutdownImGuiPlatform(ImGuiContext& context) const noexcept override;

    /// @brief Polls events for every GLFW window; callbacks run before return.
    /// @return Success or a GLFW event-processing error.
    [[nodiscard]] auto pollEvents() const -> Result<void>;

    /// @brief Waits for events and returns when one arrives.
    /// @return Success or a GLFW event-processing error; may block indefinitely.
    [[nodiscard]] auto waitForEvents() const -> Result<void>;

    /// @brief Runs an event loop until the window closes, the callback stops, or an error occurs.
    /// The first callback and the first callback after waiting receive zero delta time. Panda does not begin a frame.
    /// @param callback Updates application state and returns Continue, WaitForEvents, Stop, or an error.
    /// @return Success on close or Stop, or the first window/callback error.
    [[nodiscard]] auto runLoop(const FrameCallback& callback) const -> Result<void>;

private:
    Window(GLFWwindow* window, std::shared_ptr<GlfwSession> session) noexcept;

    [[nodiscard]] auto checkUsable() const -> Result<void>;

    GLFWwindow* _window {nullptr};
    std::shared_ptr<GlfwSession> _session;
    mutable bool _imguiPlatformInitialized {false};
};

}
