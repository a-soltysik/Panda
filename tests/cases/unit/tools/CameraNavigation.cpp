#include <gtest/gtest.h>
#include <imgui.h>

#include <panda/base/Error.hpp>
#include <panda/tools/camera/Navigation.hpp>

namespace
{
class ImGuiFrame final
{
public:
    ImGuiFrame()
        : _context {ImGui::CreateContext()}
    {
        ImGui::SetCurrentContext(_context);
        auto& imguiIo = ImGui::GetIO();
        imguiIo.DisplaySize = {640.0F, 480.0F};
        imguiIo.DeltaTime = 1.0F / 60.0F;
        EXPECT_TRUE(imguiIo.Fonts->Build());
    }

    ImGuiFrame(const ImGuiFrame&) = delete;
    auto operator=(const ImGuiFrame&) -> ImGuiFrame& = delete;
    ImGuiFrame(ImGuiFrame&&) = delete;
    auto operator=(ImGuiFrame&&) -> ImGuiFrame& = delete;

    ~ImGuiFrame()
    {
        ImGui::SetCurrentContext(_context);
        if (_frameActive)
        {
            ImGui::EndFrame();
        }
        ImGui::DestroyContext(_context);
    }

    void beginFrame()
    {
        ImGui::NewFrame();
        _frameActive = true;
    }

    [[nodiscard]] static auto getIo() -> ImGuiIO&
    {
        return ImGui::GetIO();
    }

private:
    ImGuiContext* _context;
    bool _frameActive {false};
};
}

TEST(CameraNavigation, RejectsInvalidBindingsBeforeReadingInput)
{
    auto bindings = panda::tools::camera::NavigationBindings {};
    bindings.backward = bindings.forward;
    const auto result = panda::tools::camera::navigate({}, bindings, 1.0F);
    ASSERT_FALSE(result);
    EXPECT_EQ(result.error().code, panda::ErrorCode::InvalidArgument);
}

TEST(CameraNavigation, MovesFromCurrentImGuiKeysWithFrameTimeLimit)
{
    auto context = ImGuiFrame {};
    ImGuiFrame::getIo().AddKeyEvent(ImGuiKey_W, true);
    context.beginFrame();
    const auto result = panda::tools::camera::navigate({}, {}, 0.2F);
    ASSERT_TRUE(result);
    EXPECT_NEAR(result->position.z, -0.5F, 1.0e-5F);
}

TEST(CameraNavigation, DoesNotMoveWhileImGuiCapturesKeyboard)
{
    auto context = ImGuiFrame {};
    ImGuiFrame::getIo().AddKeyEvent(ImGuiKey_W, true);
    context.beginFrame();
    ImGuiFrame::getIo().WantCaptureKeyboard = true;
    const auto result = panda::tools::camera::navigate({}, {}, 0.1F);
    ASSERT_TRUE(result);
    EXPECT_EQ(result->position, glm::vec3 {});
}
