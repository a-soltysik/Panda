#include <gtest/gtest.h>
#include <imgui.h>

#include <glm/geometric.hpp>
#include <limits>
#include <panda/Error.hpp>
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

    void endFrame()
    {
        ImGui::EndFrame();
        _frameActive = false;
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

    bindings = {};
    bindings.forward = ImGuiKey_None;
    EXPECT_FALSE(panda::tools::camera::navigate({}, bindings, 1.0F));

    bindings = {};
    bindings.speedMetersPerSecond = 0.0F;
    EXPECT_FALSE(panda::tools::camera::navigate({}, bindings, 1.0F));

    bindings = {};
    bindings.lookButton = ImGuiMouseButton_COUNT;
    EXPECT_FALSE(panda::tools::camera::navigate({}, bindings, 1.0F));
}

TEST(CameraNavigation, RejectsInvalidTimeAndMissingImGuiContext)
{
    auto context = ImGuiFrame {};
    EXPECT_FALSE(panda::tools::camera::navigate({}, {}, -1.0F));
    EXPECT_FALSE(panda::tools::camera::navigate({}, {}, std::numeric_limits<float>::infinity()));

    ImGui::SetCurrentContext(nullptr);
    const auto noContext = panda::tools::camera::navigate({}, {}, 0.0F);
    ASSERT_FALSE(noContext);
    EXPECT_EQ(noContext.error().code, panda::ErrorCode::InvalidArgument);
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

    ImGuiFrame::getIo().WantCaptureKeyboard = false;
    ImGuiFrame::getIo().WantTextInput = true;
    const auto textInput = panda::tools::camera::navigate({}, {}, 0.1F);
    ASSERT_TRUE(textInput);
    EXPECT_EQ(textInput->position, glm::vec3 {});
}

TEST(CameraNavigation, NormalizesCombinedMovementAcrossAllAxes)
{
    auto context = ImGuiFrame {};
    ImGuiFrame::getIo().AddKeyEvent(ImGuiKey_W, true);
    ImGuiFrame::getIo().AddKeyEvent(ImGuiKey_D, true);
    ImGuiFrame::getIo().AddKeyEvent(ImGuiKey_E, true);
    context.beginFrame();

    const auto moved = panda::tools::camera::navigate({}, {}, 0.1F);

    ASSERT_TRUE(moved);
    EXPECT_GT(moved->position.x, 0.0F);
    EXPECT_GT(moved->position.y, 0.0F);
    EXPECT_LT(moved->position.z, 0.0F);
    EXPECT_NEAR(glm::length(moved->position), 0.5F, 1.0e-5F);
}

TEST(CameraNavigation, AppliesMouseLookOnlyWhenCapturedInputAllowsIt)
{
    auto context = ImGuiFrame {};
    auto& imguiIo = ImGuiFrame::getIo();
    imguiIo.AddMousePosEvent(0.0F, 0.0F);
    context.beginFrame();
    context.endFrame();
    imguiIo.AddMouseButtonEvent(ImGuiMouseButton_Right, true);
    context.beginFrame();
    EXPECT_TRUE(ImGui::IsMouseDown(ImGuiMouseButton_Right));
    context.endFrame();
    imguiIo.AddMousePosEvent(10.0F, 5.0F);
    context.beginFrame();

    const auto looked = panda::tools::camera::navigate({}, {}, 0.0F);

    ASSERT_TRUE(looked);
    auto forward = looked->rotation * glm::vec3 {0.0F, 0.0F, -1.0F};
    EXPECT_GT(forward.x, 0.0F);
    EXPECT_LT(forward.y, 0.0F);

    context.endFrame();
    imguiIo.AddMousePosEvent(10.0F, 1005.0F);
    context.beginFrame();
    const auto clamped = panda::tools::camera::navigate({}, {}, 0.0F);
    ASSERT_TRUE(clamped);
    forward = clamped->rotation * glm::vec3 {0.0F, 0.0F, -1.0F};
    EXPECT_LT(forward.y, -0.99F);
    EXPECT_GT(forward.y, -1.0F);

    imguiIo.WantCaptureMouse = true;
    const auto captured = panda::tools::camera::navigate({}, {}, 0.0F);
    ASSERT_TRUE(captured);
    EXPECT_EQ(captured->rotation, panda::math::Transform {}.rotation);

    imguiIo.WantCaptureMouse = false;
    auto bindings = panda::tools::camera::NavigationBindings {};
    bindings.invertMouseY = true;
    const auto inverted = panda::tools::camera::navigate({}, bindings, 0.0F);
    ASSERT_TRUE(inverted);
    forward = inverted->rotation * glm::vec3 {0.0F, 0.0F, -1.0F};
    EXPECT_GT(forward.y, 0.99F);
}
