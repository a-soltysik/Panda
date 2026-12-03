#define GLFW_INCLUDE_NONE
#ifdef _WIN32
#    ifndef NOMINMAX
#        define NOMINMAX
#    endif
#    ifndef GLFW_EXPOSE_NATIVE_WIN32
#        define GLFW_EXPOSE_NATIVE_WIN32
#    endif
#endif
#include <GLFW/glfw3.h>
#ifdef _WIN32
#    include <GLFW/glfw3native.h>
#endif
#include <vulkan/vulkan_core.h>

#include <cstdint>

#include "GlfwMock.hpp"
#include "ScopedMock.hpp"

extern "C" {
auto glfwInit() -> int
{
    return panda::test::ScopedMock<panda::test::GlfwMock>::getActiveMock().glfwInit();
}

void glfwTerminate()
{
    panda::test::ScopedMock<panda::test::GlfwMock>::getActiveMock().glfwTerminate();
}

auto glfwSetErrorCallback(GLFWerrorfun callback) -> GLFWerrorfun
{
    return panda::test::ScopedMock<panda::test::GlfwMock>::getActiveMock().glfwSetErrorCallback(callback);
}

auto glfwGetError(const char** description) -> int
{
    return panda::test::ScopedMock<panda::test::GlfwMock>::getActiveMock().glfwGetError(description);
}

void glfwDefaultWindowHints()
{
    panda::test::ScopedMock<panda::test::GlfwMock>::getActiveMock().glfwDefaultWindowHints();
}

void glfwWindowHint(int hint, int value)
{
    panda::test::ScopedMock<panda::test::GlfwMock>::getActiveMock().glfwWindowHint(hint, value);
}

auto glfwCreateWindow(int width, int height, const char* title, GLFWmonitor* monitor, GLFWwindow* share) -> GLFWwindow*
{
    return panda::test::ScopedMock<panda::test::GlfwMock>::getActiveMock().glfwCreateWindow(width,
                                                                                            height,
                                                                                            title,
                                                                                            monitor,
                                                                                            share);
}

void glfwDestroyWindow(GLFWwindow* window)
{
    panda::test::ScopedMock<panda::test::GlfwMock>::getActiveMock().glfwDestroyWindow(window);
}

auto glfwWindowShouldClose(GLFWwindow* window) -> int
{
    return panda::test::ScopedMock<panda::test::GlfwMock>::getActiveMock().glfwWindowShouldClose(window);
}

void glfwGetWindowSize(GLFWwindow* window, int* width, int* height)
{
    panda::test::ScopedMock<panda::test::GlfwMock>::getActiveMock().glfwGetWindowSize(window, width, height);
}

void glfwSetWindowSize(GLFWwindow* window, int width, int height)
{
    panda::test::ScopedMock<panda::test::GlfwMock>::getActiveMock().glfwSetWindowSize(window, width, height);
}

void glfwIconifyWindow(GLFWwindow* window)
{
    panda::test::ScopedMock<panda::test::GlfwMock>::getActiveMock().glfwIconifyWindow(window);
}

void glfwRestoreWindow(GLFWwindow* window)
{
    panda::test::ScopedMock<panda::test::GlfwMock>::getActiveMock().glfwRestoreWindow(window);
}

void glfwGetFramebufferSize(GLFWwindow* window, int* width, int* height)
{
    panda::test::ScopedMock<panda::test::GlfwMock>::getActiveMock().glfwGetFramebufferSize(window, width, height);
}

auto glfwGetWindowAttrib(GLFWwindow* window, int attribute) -> int
{
    return panda::test::ScopedMock<panda::test::GlfwMock>::getActiveMock().glfwGetWindowAttrib(window, attribute);
}

void glfwGetMonitorContentScale(GLFWmonitor* monitor, float* xscale, float* yscale)
{
    panda::test::ScopedMock<panda::test::GlfwMock>::getActiveMock().glfwGetMonitorContentScale(monitor, xscale, yscale);
}

auto glfwSetMonitorCallback(GLFWmonitorfun callback) -> GLFWmonitorfun
{
    return panda::test::ScopedMock<panda::test::GlfwMock>::getActiveMock().glfwSetMonitorCallback(callback);
}

void glfwGetWindowContentScale(GLFWwindow* window, float* xscale, float* yscale)
{
    panda::test::ScopedMock<panda::test::GlfwMock>::getActiveMock().glfwGetWindowContentScale(window, xscale, yscale);
}

auto glfwSetWindowFocusCallback(GLFWwindow* window, GLFWwindowfocusfun callback) -> GLFWwindowfocusfun
{
    return panda::test::ScopedMock<panda::test::GlfwMock>::getActiveMock().glfwSetWindowFocusCallback(window, callback);
}

auto glfwGetInputMode(GLFWwindow* window, int mode) -> int
{
    return panda::test::ScopedMock<panda::test::GlfwMock>::getActiveMock().glfwGetInputMode(window, mode);
}

void glfwSetInputMode(GLFWwindow* window, int mode, int value)
{
    panda::test::ScopedMock<panda::test::GlfwMock>::getActiveMock().glfwSetInputMode(window, mode, value);
}

auto glfwGetKeyName(int key, int scancode) -> const char*
{
    return panda::test::ScopedMock<panda::test::GlfwMock>::getActiveMock().glfwGetKeyName(key, scancode);
}

auto glfwGetKey(GLFWwindow* window, int key) -> int
{
    return panda::test::ScopedMock<panda::test::GlfwMock>::getActiveMock().glfwGetKey(window, key);
}

void glfwGetCursorPos(GLFWwindow* window, double* xpos, double* ypos)
{
    panda::test::ScopedMock<panda::test::GlfwMock>::getActiveMock().glfwGetCursorPos(window, xpos, ypos);
}

void glfwSetCursorPos(GLFWwindow* window, double xpos, double ypos)
{
    panda::test::ScopedMock<panda::test::GlfwMock>::getActiveMock().glfwSetCursorPos(window, xpos, ypos);
}

auto glfwCreateStandardCursor(int shape) -> GLFWcursor*
{
    return panda::test::ScopedMock<panda::test::GlfwMock>::getActiveMock().glfwCreateStandardCursor(shape);
}

void glfwDestroyCursor(GLFWcursor* cursor)
{
    panda::test::ScopedMock<panda::test::GlfwMock>::getActiveMock().glfwDestroyCursor(cursor);
}

void glfwSetCursor(GLFWwindow* window, GLFWcursor* cursor)
{
    panda::test::ScopedMock<panda::test::GlfwMock>::getActiveMock().glfwSetCursor(window, cursor);
}

auto glfwSetKeyCallback(GLFWwindow* window, GLFWkeyfun callback) -> GLFWkeyfun
{
    return panda::test::ScopedMock<panda::test::GlfwMock>::getActiveMock().glfwSetKeyCallback(window, callback);
}

auto glfwSetCharCallback(GLFWwindow* window, GLFWcharfun callback) -> GLFWcharfun
{
    return panda::test::ScopedMock<panda::test::GlfwMock>::getActiveMock().glfwSetCharCallback(window, callback);
}

auto glfwSetMouseButtonCallback(GLFWwindow* window, GLFWmousebuttonfun callback) -> GLFWmousebuttonfun
{
    return panda::test::ScopedMock<panda::test::GlfwMock>::getActiveMock().glfwSetMouseButtonCallback(window, callback);
}

auto glfwSetCursorPosCallback(GLFWwindow* window, GLFWcursorposfun callback) -> GLFWcursorposfun
{
    return panda::test::ScopedMock<panda::test::GlfwMock>::getActiveMock().glfwSetCursorPosCallback(window, callback);
}

auto glfwSetCursorEnterCallback(GLFWwindow* window, GLFWcursorenterfun callback) -> GLFWcursorenterfun
{
    return panda::test::ScopedMock<panda::test::GlfwMock>::getActiveMock().glfwSetCursorEnterCallback(window, callback);
}

auto glfwSetScrollCallback(GLFWwindow* window, GLFWscrollfun callback) -> GLFWscrollfun
{
    return panda::test::ScopedMock<panda::test::GlfwMock>::getActiveMock().glfwSetScrollCallback(window, callback);
}

auto glfwGetGamepadState(int jid, GLFWgamepadstate* state) -> int
{
    return panda::test::ScopedMock<panda::test::GlfwMock>::getActiveMock().glfwGetGamepadState(jid, state);
}

auto glfwGetPlatform() -> int
{
    return panda::test::ScopedMock<panda::test::GlfwMock>::getActiveMock().glfwGetPlatform();
}

void glfwSetClipboardString(GLFWwindow* window, const char* string)
{
    panda::test::ScopedMock<panda::test::GlfwMock>::getActiveMock().glfwSetClipboardString(window, string);
}

auto glfwGetClipboardString(GLFWwindow* window) -> const char*
{
    return panda::test::ScopedMock<panda::test::GlfwMock>::getActiveMock().glfwGetClipboardString(window);
}

auto glfwGetTime() -> double
{
    return panda::test::ScopedMock<panda::test::GlfwMock>::getActiveMock().glfwGetTime();
}

#ifdef _WIN32
auto glfwGetWin32Window(GLFWwindow* window) -> decltype(::glfwGetWin32Window(window))
{
    return panda::test::ScopedMock<panda::test::GlfwMock>::getActiveMock().glfwGetWin32Window(window);
}
#endif

void glfwPollEvents()
{
    panda::test::ScopedMock<panda::test::GlfwMock>::getActiveMock().glfwPollEvents();
}

void glfwWaitEvents()
{
    panda::test::ScopedMock<panda::test::GlfwMock>::getActiveMock().glfwWaitEvents();
}

auto glfwGetRequiredInstanceExtensions(std::uint32_t* count) -> const char**
{
    return panda::test::ScopedMock<panda::test::GlfwMock>::getActiveMock().glfwGetRequiredInstanceExtensions(count);
}

auto glfwCreateWindowSurface(VkInstance instance,
                             GLFWwindow* window,
                             const VkAllocationCallbacks* allocator,
                             VkSurfaceKHR* surface) -> VkResult
{
    return panda::test::ScopedMock<panda::test::GlfwMock>::getActiveMock().glfwCreateWindowSurface(instance,
                                                                                                   window,
                                                                                                   allocator,
                                                                                                   surface);
}
}
