#pragma once
#include <gmock/gmock.h>

#include <expected>
#include <panda/Error.hpp>
#include <panda/vulkan/WindowSurface.hpp>
#include <string>
#include <vector>
#include <vulkan/vulkan.hpp>

namespace panda::test
{
class WindowSurfaceMock : public panda::vulkan::WindowSurface
{
public:
    using ExtensionResult = std::expected<std::vector<std::string>, Error>;
    using SurfaceResult = std::expected<vk::SurfaceKHR, Error>;
    using ExtentResult = std::expected<glm::uvec2, Error>;

    // gMock cannot generate trailing-return declarations.
    // NOLINTBEGIN(modernize-use-trailing-return-type)
    MOCK_METHOD(ExtensionResult, getRequiredInstanceExtensions, (), (const, override));

    MOCK_METHOD(SurfaceResult, createSurface, (vk::Instance), (const, override));

    MOCK_METHOD(ExtentResult, getFramebufferExtent, (), (const, override));
    // NOLINTEND(modernize-use-trailing-return-type)
};
}
