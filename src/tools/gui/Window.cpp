#include "panda/window/Window.hpp"

#include <panda/Error.hpp>

#include "GlfwSession.hpp"

#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>
#include <backends/imgui_impl_glfw.h>
#include <imgui.h>
#include <vulkan/vulkan_core.h>

#include <cstdint>
#include <expected>
#include <glm/ext/vector_uint2.hpp>
#include <limits>
#include <memory>
#include <panda/Stopwatch.hpp>
#include <panda/diagnostics/Assert.hpp>
#include <panda/diagnostics/log/Logger.hpp>
#include <panda/vulkan/Error.hpp>
#include <ranges>
#include <source_location>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>
#include <vulkan/vulkan.hpp>

namespace panda::window
{
namespace
{
auto isValidWindowSize(glm::uvec2 size) -> bool
{
    static constexpr auto maximumDimension = static_cast<unsigned int>(std::numeric_limits<int>::max());
    return size.x != 0 && size.y != 0 && size.x <= maximumDimension && size.y <= maximumDimension;
}

auto validateWindowRequest(glm::uvec2 size, const char* name) -> Result<void>
{
    if (name == nullptr || !isValidWindowSize(size))
    {
        static constexpr auto message =
            std::string_view {"Window requires a non-null title and positive dimensions within INT_MAX"};
        log::warning("{}", message);
        return std::unexpected {makeError(ErrorCode::InvalidArgument, std::string {message})};
    }
    return {};
}

auto createNativeWindow(glm::uvec2 size, const char* name, std::source_location source) -> Result<GLFWwindow*>
{
    GlfwSession::clearError();
    glfwDefaultWindowHints();
    glfwWindowHint(GLFW_CLIENT_API, GLFW_NO_API);
    if (auto configured = GlfwSession::checkError(source); !configured)
    {
        return std::unexpected {std::move(configured.error())};
    }
    auto* const window = glfwCreateWindow(static_cast<int>(size.x), static_cast<int>(size.y), name, nullptr, nullptr);
    if (window == nullptr)
    {
        return std::unexpected {GlfwSession::takeError(source)};
    }
    if (const auto created = GlfwSession::checkError(source); !created)
    {
        glfwDestroyWindow(window);
        return std::unexpected {created.error()};
    }
    return window;
}

auto readFramebufferSize(GLFWwindow* window) -> Result<glm::uvec2>
{
    GlfwSession::clearError();
    auto width = 0;
    auto height = 0;
    glfwGetFramebufferSize(window, &width, &height);
    if (auto result = GlfwSession::checkError(); !result)
    {
        return std::unexpected {std::move(result.error())};
    }
    if (width < 0 || height < 0)
    {
        return std::unexpected {makeError(ErrorCode::BackendFailure, "GLFW reported negative framebuffer dimensions")};
    }
    return glm::uvec2 {static_cast<std::uint32_t>(width), static_cast<std::uint32_t>(height)};
}

auto isWindowIconified(GLFWwindow* window) -> Result<bool>
{
    GlfwSession::clearError();
    const auto iconified = glfwGetWindowAttrib(window, GLFW_ICONIFIED) == GLFW_TRUE;
    if (auto result = GlfwSession::checkError(); !result)
    {
        return std::unexpected {std::move(result.error())};
    }
    return iconified;
}

struct WindowLoopClock
{
    Stopwatch stopwatch;
    bool resetDelta {true};
};

class WindowRunLoop final
{
public:
    explicit WindowRunLoop(GlfwSession& session) noexcept
        : _session {session}
    {
    }

    WindowRunLoop(const WindowRunLoop&) = delete;
    auto operator=(const WindowRunLoop&) -> WindowRunLoop& = delete;
    WindowRunLoop(WindowRunLoop&&) = delete;
    auto operator=(WindowRunLoop&&) -> WindowRunLoop& = delete;

    ~WindowRunLoop()
    {
        _session.endRunLoop();
    }

private:
    GlfwSession& _session;
};

auto waitForEventsAndResetClock(const Window& window, WindowLoopClock& clock) -> Result<void>
{
    if (const auto waited = window.waitForEvents(); !waited)
    {
        return std::unexpected {waited.error()};
    }
    clock.stopwatch.start();
    clock.resetDelta = true;
    return {};
}

auto invokeFrameCallback(const Window::FrameCallback& callback, Window::FrameInfo info) -> Result<Window::LoopAction>
{
    try
    {
        return callback(info);
    }
    catch (...)
    {
        return std::unexpected {makeError(ErrorCode::BackendFailure, "Window frame callback threw an exception")};
    }
}

auto applyLoopAction(const Window& window, Window::LoopAction action, WindowLoopClock& clock) -> Result<bool>
{
    switch (action)
    {
    case Window::LoopAction::Stop:
        return true;
    case Window::LoopAction::WaitForEvents:
        return waitForEventsAndResetClock(window, clock).transform([] {
            return false;
        });
    case Window::LoopAction::Continue:
        return window.pollEvents().transform([] {
            return false;
        });
    }
    return std::unexpected {makeError(ErrorCode::InvalidArgument, "Window callback returned an invalid loop action")};
}

auto runActiveFrame(const Window& window,
                    const Window::FrameCallback& callback,
                    glm::uvec2 extent,
                    WindowLoopClock& clock) -> Result<bool>
{
    const auto deltaSeconds = clock.resetDelta ? 0.0F : clock.stopwatch.takeDeltaSeconds();
    clock.resetDelta = false;
    const auto action =
        invokeFrameCallback(callback, Window::FrameInfo {.framebufferExtent = extent, .deltaSeconds = deltaSeconds});
    if (!action)
    {
        return std::unexpected {action.error()};
    }
    return applyLoopAction(window, *action, clock);
}

auto processFrame(const Window& window,
                  const Window::FrameCallback& callback,
                  glm::uvec2 extent,
                  WindowLoopClock& clock) -> Result<bool>
{
    if (extent.x == 0 || extent.y == 0)
    {
        if (const auto waited = waitForEventsAndResetClock(window, clock); !waited)
        {
            return std::unexpected {waited.error()};
        }
        return false;
    }
    return runActiveFrame(window, callback, extent, clock);
}

auto runLoopIteration(const Window& window, const Window::FrameCallback& callback, WindowLoopClock& clock)
    -> Result<bool>
{
    const auto closed = window.shouldClose();
    if (!closed)
    {
        return std::unexpected {closed.error()};
    }
    if (*closed)
    {
        return true;
    }
    const auto extent = window.getFramebufferExtent();
    if (!extent)
    {
        return std::unexpected {extent.error()};
    }
    return processFrame(window, callback, *extent, clock);
}

auto runLoopIterations(const Window& window, const Window::FrameCallback& callback) -> Result<void>
{
    auto clock = WindowLoopClock {};
    clock.stopwatch.start();
    auto iteration = Result<bool> {false};
    while (iteration && !*iteration)
    {
        iteration = runLoopIteration(window, callback, clock);
    }
    if (!iteration)
    {
        return std::unexpected {iteration.error()};
    }
    return {};
}
}

Window::Window(GLFWwindow* window, std::shared_ptr<GlfwSession> session) noexcept
    : _window {window},
      _session {std::move(session)}
{
}

Window::Window(Window&& other) noexcept
    : _window {std::exchange(other._window, nullptr)},
      _session {std::move(other._session)},
      _imguiPlatformInitialized {std::exchange(other._imguiPlatformInitialized, false)}
{
    if (_window != nullptr)
    {
        expect(_session, "Cannot move a moved-from Window").expectThread();
    }
}

Window::~Window() noexcept
{
    if (_window != nullptr)
    {
        expect(_session, "Cannot destroy a moved-from Window").expectThread();
        GlfwSession::clearError();
        glfwDestroyWindow(_window);
        expect(GlfwSession::checkError(), "Cannot safely destroy GLFW window");
    }
}

auto Window::create(glm::uvec2 size, const char* name) -> Result<Window>
{
    if (const auto valid = validateWindowRequest(size, name); !valid)
    {
        return std::unexpected {valid.error()};
    }
    auto acquired = GlfwSession::acquire();
    if (!acquired)
    {
        return std::unexpected {std::move(acquired.error())};
    }
    auto session = *std::move(acquired);
    auto nativeWindow = createNativeWindow(size, name, std::source_location::current());
    if (!nativeWindow)
    {
        return std::unexpected {std::move(nativeWindow.error())};
    }
    auto window = Window {*nativeWindow, std::move(session)};
    log::info("Window '{}' created, {}x{}", name, size.x, size.y);
    return window;
}

auto Window::isValid() const noexcept -> bool
{
    return _window != nullptr;
}

auto Window::checkUsable() const -> Result<void>
{
    expect(_window != nullptr, "Cannot use a moved-from Window");
    return expect(_session, "Cannot use a moved-from Window").checkThread();
}

auto Window::shouldClose() const -> Result<bool>
{
    if (auto usable = checkUsable(); !usable)
    {
        return std::unexpected {usable.error()};
    }
    GlfwSession::clearError();
    const auto closed = glfwWindowShouldClose(_window) == GLFW_TRUE;
    return GlfwSession::checkError().transform([closed] {
        return closed;
    });
}

auto Window::pollEvents() const -> Result<void>
{
    if (auto usable = checkUsable(); !usable)
    {
        return std::unexpected {usable.error()};
    }
    GlfwSession::clearError();
    glfwPollEvents();
    return GlfwSession::checkError();
}

auto Window::getSize() const -> Result<glm::uvec2>
{
    if (auto usable = checkUsable(); !usable)
    {
        return std::unexpected {usable.error()};
    }
    GlfwSession::clearError();
    auto width = 0;
    auto height = 0;
    glfwGetWindowSize(_window, &width, &height);
    if (auto result = GlfwSession::checkError(); !result)
    {
        return std::unexpected {std::move(result.error())};
    }
    if (width < 0 || height < 0)
    {
        return std::unexpected {makeError(ErrorCode::BackendFailure, "GLFW reported negative window dimensions")};
    }
    return glm::uvec2 {static_cast<unsigned int>(width), static_cast<unsigned int>(height)};
}

auto Window::setSize(glm::uvec2 size) -> Result<void>
{
    if (auto usable = checkUsable(); !usable)
    {
        return std::unexpected {usable.error()};
    }
    if (!isValidWindowSize(size))
    {
        return std::unexpected {
            makeError(ErrorCode::InvalidArgument, "Window size must be positive and within INT_MAX")};
    }
    GlfwSession::clearError();
    glfwSetWindowSize(_window, static_cast<int>(size.x), static_cast<int>(size.y));
    return GlfwSession::checkError();
}

auto Window::setMinimized(bool minimized) -> Result<void>
{
    if (auto usable = checkUsable(); !usable)
    {
        return std::unexpected {usable.error()};
    }
    GlfwSession::clearError();
    if (minimized)
    {
        glfwIconifyWindow(_window);
    }
    else
    {
        glfwRestoreWindow(_window);
    }
    return GlfwSession::checkError();
}

auto Window::isMinimized() const -> Result<bool>
{
    if (auto usable = checkUsable(); !usable)
    {
        return std::unexpected {usable.error()};
    }
    return isWindowIconified(_window);
}

auto Window::getRequiredInstanceExtensions() const -> Result<std::vector<std::string>>
{
    if (auto usable = checkUsable(); !usable)
    {
        return std::unexpected {usable.error()};
    }
    GlfwSession::clearError();
    auto count = std::uint32_t {0};
    const auto* names = glfwGetRequiredInstanceExtensions(&count);
    if (names == nullptr || count == 0)
    {
        return std::unexpected {GlfwSession::takeError()};
    }
    if (const auto checked = GlfwSession::checkError(); !checked)
    {
        return std::unexpected {checked.error()};
    }
    return std::span {names, count} | std::ranges::to<std::vector<std::string>>();
}

auto Window::createSurface(vk::Instance instance) const -> Result<vk::SurfaceKHR>
{
    if (auto usable = checkUsable(); !usable)
    {
        return std::unexpected {usable.error()};
    }
    if (!instance)
    {
        return std::unexpected {makeError(ErrorCode::InvalidArgument, "Vulkan instance is null")};
    }
    GlfwSession::clearError();
    auto* surface = VkSurfaceKHR {};
    const auto result = static_cast<vk::Result>(glfwCreateWindowSurface(instance, _window, nullptr, &surface));
    if (const auto checked = GlfwSession::checkError(); !checked)
    {
        return std::unexpected {checked.error()};
    }
    if (result != vk::Result::eSuccess)
    {
        return std::unexpected {panda::vulkan::makeVulkanError(result)};
    }
    return surface;
}

auto Window::getFramebufferExtent() const -> Result<glm::uvec2>
{
    if (auto usable = checkUsable(); !usable)
    {
        return std::unexpected {usable.error()};
    }
    const auto extent = readFramebufferSize(_window);
    if (!extent)
    {
        return std::unexpected {extent.error()};
    }
    const auto iconified = isWindowIconified(_window);
    if (!iconified)
    {
        return std::unexpected {iconified.error()};
    }
    return *iconified ? glm::uvec2 {} : *extent;
}

auto Window::waitForEvents() const -> Result<void>
{
    if (auto usable = checkUsable(); !usable)
    {
        return std::unexpected {usable.error()};
    }
    GlfwSession::clearError();
    glfwWaitEvents();
    return GlfwSession::checkError();
}

auto Window::runLoop(const FrameCallback& callback) const -> Result<void>
{
    if (auto usable = checkUsable(); !usable)
    {
        return std::unexpected {usable.error()};
    }
    if (!callback)
    {
        return std::unexpected {makeError(ErrorCode::InvalidArgument, "Window run loop requires a frame callback")};
    }

    auto& session = expect(_session, "Cannot use a moved-from Window");
    if (const auto entered = session.beginRunLoop(); !entered)
    {
        return std::unexpected {entered.error()};
    }
    const auto runLoop = WindowRunLoop {session};
    return runLoopIterations(*this, callback);
}

auto Window::getId() const -> Id
{
    expect(checkUsable(), "Window identity requires the owning main thread");
    return Id {reinterpret_cast<std::uintptr_t>(_window)};
}

auto Window::initializeImGuiPlatform(ImGuiContext& context) const -> Result<void>
{
    if (auto usable = checkUsable(); !usable)
    {
        return std::unexpected {usable.error()};
    }
    if (_imguiPlatformInitialized)
    {
        return std::unexpected {makeError(ErrorCode::InvalidArgument, "ImGui platform backend is already initialized")};
    }
    ImGui::SetCurrentContext(&context);
    GlfwSession::clearError();
    const auto initialized = ImGui_ImplGlfw_InitForVulkan(_window, true);
    if (const auto checked = GlfwSession::checkError(); !checked)
    {
        return std::unexpected {checked.error()};
    }
    if (!initialized)
    {
        return std::unexpected {makeError(ErrorCode::BackendFailure, "Could not initialize the GLFW ImGui backend")};
    }
    _imguiPlatformInitialized = true;
    return {};
}

auto Window::beginImGuiPlatformFrame(ImGuiContext& context) const -> Result<void>
{
    if (auto usable = checkUsable(); !usable)
    {
        return std::unexpected {usable.error()};
    }
    if (!_imguiPlatformInitialized)
    {
        return std::unexpected {makeError(ErrorCode::Unsupported, "The GLFW ImGui backend is not initialized")};
    }
    ImGui::SetCurrentContext(&context);
    GlfwSession::clearError();
    ImGui_ImplGlfw_NewFrame();
    return GlfwSession::checkError();
}

void Window::shutdownImGuiPlatform(ImGuiContext& context) const noexcept
{
    expect(_window != nullptr && _session != nullptr, "Cannot use a moved-from Window");
    _session->expectThread();
    if (_imguiPlatformInitialized)
    {
        ImGui::SetCurrentContext(&context);
        GlfwSession::clearError();
        ImGui_ImplGlfw_Shutdown();
        expect(GlfwSession::checkError(), "Cannot safely shut down GLFW ImGui platform backend");
        _imguiPlatformInitialized = false;
    }
}

}
