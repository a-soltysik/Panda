#pragma once

#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>
#include <gmock/gmock.h>
#include <vulkan/vulkan_core.h>

#include <cstdint>

#ifdef _WIN32
#    ifndef NOMINMAX
#        define NOMINMAX
#    endif
#    ifndef GLFW_EXPOSE_NATIVE_WIN32
#        define GLFW_EXPOSE_NATIVE_WIN32
#    endif
#    include <GLFW/glfw3native.h>
#endif

// Opaque identity tokens only: no simulated window behavior or ownership.
struct GLFWwindow
{
};

namespace panda::test
{
class GlfwMock
{
public:
    // gMock cannot generate trailing-return declarations.
    // NOLINTBEGIN(modernize-use-trailing-return-type)
    MOCK_METHOD(int, glfwInit, (), ());

    MOCK_METHOD(void, glfwTerminate, (), ());

    MOCK_METHOD(GLFWerrorfun, glfwSetErrorCallback, (GLFWerrorfun), ());

    MOCK_METHOD(int, glfwGetError, (const char**), ());

    MOCK_METHOD(void, glfwDefaultWindowHints, (), ());

    MOCK_METHOD(void, glfwWindowHint, (int, int), ());

    MOCK_METHOD(GLFWwindow*, glfwCreateWindow, (int, int, const char*, GLFWmonitor*, GLFWwindow*), ());

    MOCK_METHOD(void, glfwDestroyWindow, (GLFWwindow*), ());

    MOCK_METHOD(int, glfwWindowShouldClose, (GLFWwindow*), ());

    MOCK_METHOD(void, glfwGetWindowSize, (GLFWwindow*, int*, int*), ());

    MOCK_METHOD(void, glfwSetWindowSize, (GLFWwindow*, int, int), ());

    MOCK_METHOD(void, glfwIconifyWindow, (GLFWwindow*), ());

    MOCK_METHOD(void, glfwRestoreWindow, (GLFWwindow*), ());

    MOCK_METHOD(void, glfwGetFramebufferSize, (GLFWwindow*, int*, int*), ());

    MOCK_METHOD(int, glfwGetWindowAttrib, (GLFWwindow*, int), ());

    MOCK_METHOD(void, glfwGetMonitorContentScale, (GLFWmonitor*, float*, float*), ());

    MOCK_METHOD(GLFWmonitorfun, glfwSetMonitorCallback, (GLFWmonitorfun), ());

    MOCK_METHOD(void, glfwGetWindowContentScale, (GLFWwindow*, float*, float*), ());

    MOCK_METHOD(GLFWwindowfocusfun, glfwSetWindowFocusCallback, (GLFWwindow*, GLFWwindowfocusfun), ());

    MOCK_METHOD(int, glfwGetInputMode, (GLFWwindow*, int), ());

    MOCK_METHOD(void, glfwSetInputMode, (GLFWwindow*, int, int), ());

    MOCK_METHOD(const char*, glfwGetKeyName, (int, int), ());

    MOCK_METHOD(int, glfwGetKey, (GLFWwindow*, int), ());

    MOCK_METHOD(void, glfwGetCursorPos, (GLFWwindow*, double*, double*), ());

    MOCK_METHOD(void, glfwSetCursorPos, (GLFWwindow*, double, double), ());

    MOCK_METHOD(GLFWcursor*, glfwCreateStandardCursor, (int), ());

    MOCK_METHOD(void, glfwDestroyCursor, (GLFWcursor*), ());

    MOCK_METHOD(void, glfwSetCursor, (GLFWwindow*, GLFWcursor*), ());

    MOCK_METHOD(GLFWkeyfun, glfwSetKeyCallback, (GLFWwindow*, GLFWkeyfun), ());

    MOCK_METHOD(GLFWcharfun, glfwSetCharCallback, (GLFWwindow*, GLFWcharfun), ());

    MOCK_METHOD(GLFWmousebuttonfun, glfwSetMouseButtonCallback, (GLFWwindow*, GLFWmousebuttonfun), ());

    MOCK_METHOD(GLFWcursorposfun, glfwSetCursorPosCallback, (GLFWwindow*, GLFWcursorposfun), ());

    MOCK_METHOD(GLFWcursorenterfun, glfwSetCursorEnterCallback, (GLFWwindow*, GLFWcursorenterfun), ());

    MOCK_METHOD(GLFWscrollfun, glfwSetScrollCallback, (GLFWwindow*, GLFWscrollfun), ());

    MOCK_METHOD(int, glfwGetGamepadState, (int, GLFWgamepadstate*), ());

    MOCK_METHOD(int, glfwGetPlatform, (), ());

    MOCK_METHOD(void, glfwSetClipboardString, (GLFWwindow*, const char*), ());

    MOCK_METHOD(const char*, glfwGetClipboardString, (GLFWwindow*), ());

    MOCK_METHOD(double, glfwGetTime, (), ());

#ifdef _WIN32
    MOCK_METHOD(HWND, glfwGetWin32Window, (GLFWwindow*), ());
#endif

    MOCK_METHOD(void, glfwPollEvents, (), ());

    MOCK_METHOD(void, glfwWaitEvents, (), ());

    MOCK_METHOD(const char**, glfwGetRequiredInstanceExtensions, (std::uint32_t*), ());

    MOCK_METHOD(VkResult,
                glfwCreateWindowSurface,
                (VkInstance, GLFWwindow*, const VkAllocationCallbacks*, VkSurfaceKHR*),
                ());
    // NOLINTEND(modernize-use-trailing-return-type)
};

}
