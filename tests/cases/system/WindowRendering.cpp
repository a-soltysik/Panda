#include <gtest/gtest.h>
#include <imgui.h>

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <expected>
#include <glm/ext/matrix_float4x4.hpp>
#include <glm/ext/vector_uint2.hpp>
#include <optional>
#include <panda/Engine.hpp>
#include <panda/EngineOptions.hpp>
#include <panda/base/Error.hpp>
#include <panda/rendering/FrameResult.hpp>
#include <panda/rendering/RenderView.hpp>
#include <panda/rendering/SampleCount.hpp>
#include <panda/rendering/WindowRenderer.hpp>
#include <panda/resources/Mesh.hpp>
#include <panda/resources/OffscreenTarget.hpp>
#include <panda/resources/Texture.hpp>
#include <panda/submission/CompletionPoint.hpp>
#include <panda/submission/UploadBatch.hpp>
#include <panda/tools/gui/Window.hpp>
#include <panda/vulkan/WindowSurface.hpp>
#include <ranges>
#include <string>
#include <utility>
#include <vector>
#include <vulkan/vulkan.hpp>

#include "EnvironmentLighting.hpp"
#include "GlfwTestSupport.hpp"
#include "LogCapture.hpp"
#include "RenderingTestSupport.hpp"
#include "TestGeometry.hpp"

namespace rendering = panda::test::rendering;

namespace
{

class SuspensibleSurface final : public panda::WindowSurface
{
public:
    explicit SuspensibleSurface(panda::tools::Window& window)
        : _window {window}
    {
    }

    void setSuspended(bool suspended) noexcept
    {
        _suspended = suspended;
    }

    [[nodiscard]] auto getRequiredInstanceExtensions() const
        -> std::expected<std::vector<std::string>, panda::Error> override
    {
        return _window.getRequiredInstanceExtensions();
    }

    [[nodiscard]] auto createSurface(vk::Instance instance) const
        -> std::expected<vk::SurfaceKHR, panda::Error> override
    {
        return _window.createSurface(instance);
    }

    [[nodiscard]] auto getFramebufferExtent() const -> std::expected<glm::uvec2, panda::Error> override
    {
        if (_suspended)
        {
            return glm::uvec2 {};
        }
        return _window.getFramebufferExtent();
    }

private:
    panda::tools::Window& _window;
    bool _suspended {false};
};

class FailingSurface final : public panda::WindowSurface
{
public:
    explicit FailingSurface(panda::tools::Window& window, bool returnNull)
        : _window {window},
          _returnNull {returnNull}
    {
    }

    [[nodiscard]] auto getRequiredInstanceExtensions() const
        -> std::expected<std::vector<std::string>, panda::Error> override
    {
        return _window.getRequiredInstanceExtensions();
    }

    [[nodiscard]] auto createSurface([[maybe_unused]] vk::Instance instance) const
        -> std::expected<vk::SurfaceKHR, panda::Error> override
    {
        if (_returnNull)
        {
            return vk::SurfaceKHR {};
        }
        return std::unexpected {panda::makeError(panda::ErrorCode::BackendFailure,
                                                 "native surface unavailable",
                                                 panda::NativeError {.api = "test surface", .code = 17})};
    }

    [[nodiscard]] auto getFramebufferExtent() const -> std::expected<glm::uvec2, panda::Error> override
    {
        return _window.getFramebufferExtent();
    }

private:
    panda::tools::Window& _window;
    bool _returnNull;
};

void verifyOptionalPerformanceSample(panda::Engine& context)
{
    if (!context.getFeatures().performance.isGpuTimestampSamplingEnabled)
    {
        return;
    }
    auto& performance = context.getPerformanceManager();
    const auto sample = performance.getLatestSample();
    ASSERT_TRUE(sample) << sample.error().message;
    ASSERT_TRUE(*sample);
    EXPECT_GT(sample->value().cpuFrameDuration, std::chrono::nanoseconds::zero());
}

auto windowRenderer(const panda::Engine& context) -> const panda::WindowRenderer&
{
    return context.getWindowRenderer();
}

void verifySampleCountSwitches(const std::vector<panda::SampleCount>& supported,
                               panda::RenderView& view,
                               const auto& render)
{
    using Count = panda::SampleCount;
    ASSERT_NE(std::ranges::find(supported, Count::One), supported.end());
    for (const auto requested : {Count::Four, Count::Four, Count::Two, Count::One, Count::Four})
    {
        view.requestedSampleCount = requested;
        const auto expected = std::ranges::max(supported | std::views::filter([&](auto count) {
                                                   return count <= requested;
                                               }));
        const auto frame = render(view);
        ASSERT_TRUE(frame) << frame.error().message;
        EXPECT_EQ(frame->status, panda::FrameResult::Status::Rendered);
        EXPECT_TRUE(frame->completion.isValid());
        EXPECT_EQ(frame->effectiveSampleCount, expected);
    }
}

void verifyCaptureSampleCount(const panda::Engine& context,
                              panda::RenderView& view,
                              const panda::OffscreenTarget& target)
{
    view.requestedSampleCount = panda::SampleCount::One;
    const auto captured = context.getWindowRenderer().renderWithCapture(view, target);
    if (captured)
    {
        EXPECT_EQ(captured->effectiveSampleCount, panda::SampleCount::One);
        rendering::verifyCompletion(context, captured->completion);
    }
    else
    {
        EXPECT_EQ(captured.error().code, panda::ErrorCode::Unsupported);
    }
}

void verifyRuntimeMsaa(const panda::Engine& context)
{
    const auto& renderer = context.getWindowRenderer();
    const auto& offscreenRenderer = context.getOffscreenRenderer();
    const auto windowCounts = renderer.getSupportedSampleCounts();
    const auto offscreenCounts = offscreenRenderer.getSupportedSampleCounts();
    ASSERT_TRUE(windowCounts) << windowCounts.error().message;
    ASSERT_TRUE(offscreenCounts) << offscreenCounts.error().message;
    const auto meshes = rendering::createUploadedCubeGroundAndCompactTriangle(context);
    ASSERT_TRUE(meshes) << meshes.error().message;
    auto view = rendering::makeCubeAndGroundView(rendering::renderExtent, *meshes);
    ASSERT_TRUE(view) << view.error().message;
    const auto target = rendering::createTestTarget(context);
    ASSERT_TRUE(target) << target.error().message;

    verifySampleCountSwitches(*windowCounts, *view, [&](const panda::RenderView& input) {
        return renderer.beginFrame().and_then([&](auto&& frameScope) {
            return frameScope.render(input);
        });
    });
    verifySampleCountSwitches(*offscreenCounts, *view, [&](const panda::RenderView& input) {
        return offscreenRenderer.beginFrame(*target).and_then([&](auto&& frameScope) {
            return frameScope.render(input);
        });
    });
    verifyCaptureSampleCount(context, *view, *target);
}

}

TEST(WindowRenderingSystem, CreatesValidatedSurfaceAndDevice)
{
    auto window = panda::tools::Window::create({160, 120}, "Panda Vulkan window smoke");
    if (!window && panda::test::isGlfwPlatformUnavailable(window.error()))
    {
        GTEST_SKIP() << "Native window platform unavailable: " << window.error().message;
    }
    ASSERT_TRUE(window.has_value());
    auto surface = SuspensibleSurface {*window};
    auto context =
        panda::Engine::createWithSurface(surface, {.applicationName = "Panda window smoke", .enableValidation = true});
    if (!context && context.error().code == panda::ErrorCode::Unsupported)
    {
        GTEST_SKIP() << context.error().message;
    }
    ASSERT_TRUE(context.has_value()) << context.error().message;
    EXPECT_TRUE(context->getFeatures().windowRenderingEnabled);
    EXPECT_TRUE(context->getFeatures().validationEnabled);
    const auto* const windowRendererBeforeMove = &windowRenderer(*context);
    const auto beforeMove = windowRenderer(*context).beginFrame().and_then([&](auto&& frameScope) {
        return frameScope.render(panda::RenderView {});
    });
    ASSERT_TRUE(beforeMove);
    auto movedEngine = std::move(*context);
    EXPECT_EQ(&windowRenderer(movedEngine), windowRendererBeforeMove);
    rendering::verifyCompletion(movedEngine, beforeMove->completion);
    EXPECT_FALSE(context->isValid());
    EXPECT_EQ(&movedEngine.getWindowRenderer(), windowRendererBeforeMove);
    for (auto index = 0; index < 3; ++index)
    {
        ASSERT_TRUE(window->processInput().has_value());
        const auto frame = windowRenderer(movedEngine).beginFrame().and_then([&](auto&& frameScope) {
            return frameScope.render(panda::RenderView {});
        });
        ASSERT_TRUE(frame.has_value()) << frame.error().message;
        EXPECT_EQ(frame->status, panda::FrameResult::Status::Rendered);
        rendering::verifyCompletion(movedEngine, frame->completion);
    }
    ASSERT_TRUE(window->setSize({240, 180}).has_value());
    ASSERT_TRUE(window->processInput().has_value());
    const auto resized = windowRenderer(movedEngine).beginFrame().and_then([&](auto&& frameScope) {
        return frameScope.render(panda::RenderView {});
    });
    ASSERT_TRUE(resized.has_value()) << resized.error().message;
    EXPECT_EQ(resized->status, panda::FrameResult::Status::Rendered);
    EXPECT_TRUE(resized->completion.isValid());

    auto captureTarget = rendering::createTestTarget(movedEngine);
    ASSERT_TRUE(captureTarget.has_value()) << captureTarget.error().message;
    const auto emptyTargetCapture =
        windowRenderer(movedEngine).renderWithCapture(panda::RenderView {}, panda::OffscreenTarget {});
    ASSERT_FALSE(emptyTargetCapture);
    EXPECT_EQ(emptyTargetCapture.error().code, panda::ErrorCode::InvalidArgument);
    auto invalidCaptureView = panda::RenderView {};
    invalidCaptureView.camera.viewProjection = glm::mat4 {0.0F};
    const auto invalidViewCapture = windowRenderer(movedEngine).renderWithCapture(invalidCaptureView, *captureTarget);
    ASSERT_FALSE(invalidViewCapture);
    EXPECT_EQ(invalidViewCapture.error().code, panda::ErrorCode::InvalidArgument);
    const auto invalidWindowFrame = windowRenderer(movedEngine).beginFrame().and_then([&](auto&& frameScope) {
        return frameScope.render(invalidCaptureView);
    });
    ASSERT_FALSE(invalidWindowFrame);
    EXPECT_EQ(invalidWindowFrame.error().code, panda::ErrorCode::InvalidArgument);

    // Native iconification is asynchronous and may be ignored by a window manager.
    // The surface reports the same zero framebuffer state deterministically.
    surface.setSuspended(true);
    const auto suspended = windowRenderer(movedEngine).beginFrame().and_then([&](auto&& frameScope) {
        return frameScope.render(panda::RenderView {});
    });
    ASSERT_TRUE(suspended.has_value());
    EXPECT_EQ(suspended->status, panda::FrameResult::Status::Suspended);
    EXPECT_FALSE(suspended->completion.isValid());
    const auto suspendedCapture = windowRenderer(movedEngine).renderWithCapture(panda::RenderView {}, *captureTarget);
    ASSERT_TRUE(suspendedCapture.has_value()) << suspendedCapture.error().message;
    EXPECT_EQ(suspendedCapture->status, panda::FrameResult::Status::Suspended);
    EXPECT_FALSE(suspendedCapture->completion.isValid());

    surface.setSuspended(false);
    const auto restored = windowRenderer(movedEngine).beginFrame().and_then([&](auto&& frameScope) {
        return frameScope.render(panda::RenderView {});
    });
    ASSERT_TRUE(restored.has_value()) << restored.error().message;
    EXPECT_EQ(restored->status, panda::FrameResult::Status::Rendered);
    EXPECT_TRUE(restored->completion.isValid());
}

TEST(WindowRenderingSystem, RendersImGuiThroughTheWindowPlatform)
{
    auto records = panda::test::LogRecords {};
    auto capture = panda::test::ProcessSinkRegistration {records};
    {
        auto window = panda::tools::Window::create(rendering::renderExtent, "Panda ImGui window smoke");
        if (!window && panda::test::isGlfwPlatformUnavailable(window.error()))
        {
            GTEST_SKIP() << window.error().message;
        }
        ASSERT_TRUE(window) << window.error().message;
        auto created = panda::Engine::createWithSurface(
            *window,
            {.applicationName = "Panda window ImGui", .enableValidation = true, .enableImGui = true});
        if (!created && created.error().code == panda::ErrorCode::Unsupported)
        {
            GTEST_SKIP() << created.error().message;
        }
        ASSERT_TRUE(created) << created.error().message;
        auto engine = std::move(*created);
        ASSERT_TRUE(engine.getFeatures().imguiEnabled);
        auto captureTarget = rendering::createTestTarget(engine);
        ASSERT_TRUE(captureTarget) << captureTarget.error().message;

        auto started = engine.getWindowRenderer().beginFrame();
        ASSERT_TRUE(started) << started.error().message;
        const auto nested = engine.getWindowRenderer().beginFrame();
        ASSERT_FALSE(nested);
        EXPECT_EQ(nested.error().code, panda::ErrorCode::InvalidArgument);
        const auto captureDuringUi = engine.getWindowRenderer().renderWithCapture(panda::RenderView {}, *captureTarget);
        ASSERT_FALSE(captureDuringUi);
        EXPECT_EQ(captureDuringUi.error().code, panda::ErrorCode::InvalidArgument);
        ASSERT_NE(started->getImGuiContext(), nullptr);
        auto frame = std::move(*started);
        ImGui::SetCurrentContext(frame.getImGuiContext());
        ImGui::Begin("window UI");
        ImGui::TextUnformatted("Rendered with platform input");
        ImGui::End();
        ImGui::GetForegroundDrawList()->AddLine({2.0F, 2.0F}, {48.0F, 32.0F}, IM_COL32(64, 255, 32, 255), 2.0F);

        const auto rendered = frame.render(panda::RenderView {});
        ASSERT_TRUE(rendered) << rendered.error().message;
        EXPECT_EQ(rendered->status, panda::FrameResult::Status::Rendered);
        ASSERT_NE(ImGui::GetDrawData(), nullptr);
        EXPECT_GT(ImGui::GetDrawData()->CmdListsCount, 0);
    }
    panda::test::expectNoLogErrors(records);
}

TEST(WindowRenderingSystem, ChangesPresentationModeWithSubmittedFrames)
{
    using Mode = panda::EngineOptions::PresentationMode;
    auto records = panda::test::LogRecords {};
    auto capture = panda::test::ProcessSinkRegistration {records};
    {
        auto window = panda::tools::Window::create(rendering::renderExtent, "Panda presentation mode smoke");
        if (!window && panda::test::isGlfwPlatformUnavailable(window.error()))
        {
            GTEST_SKIP() << window.error().message;
        }
        ASSERT_TRUE(window) << window.error().message;
        auto context = panda::Engine::createWithSurface(*window, {.enableValidation = true});
        if (!context && context.error().code == panda::ErrorCode::Unsupported)
        {
            GTEST_SKIP() << context.error().message;
        }
        ASSERT_TRUE(context) << context.error().message;
        const auto& renderer = context->getWindowRenderer();
        const auto modes = renderer.getSupportedPresentationModes();
        ASSERT_TRUE(modes) << modes.error().message;
        const auto alternate = std::ranges::find_if(*modes, [](auto mode) {
            return mode != Mode::Fifo;
        });
        if (alternate == modes->end())
        {
            GTEST_SKIP() << "The surface supports only FIFO";
        }

        const auto view = panda::RenderView {};
        const auto initial = renderer.beginFrame().and_then([&](auto&& frameScope) {
            return frameScope.render(view);
        });
        ASSERT_TRUE(initial) << initial.error().message;
        ASSERT_TRUE(initial->completion.isValid());
        ASSERT_TRUE(renderer.setPresentationMode(*alternate));
        EXPECT_EQ(renderer.getEffectivePresentationMode(), Mode::Fifo);
        const auto target = rendering::createTestTarget(*context);
        ASSERT_TRUE(target) << target.error().message;
        const auto offscreen = context->getOffscreenRenderer().beginFrame(*target).and_then([&](auto&& frameScope) {
            return frameScope.render(view);
        });
        ASSERT_TRUE(offscreen) << offscreen.error().message;
        EXPECT_EQ(offscreen->status, panda::FrameResult::Status::Rendered);
        EXPECT_EQ(renderer.getEffectivePresentationMode(), Mode::Fifo);

        const auto switched = renderer.beginFrame().and_then([&](auto&& frameScope) {
            return frameScope.render(view);
        });
        ASSERT_TRUE(switched) << switched.error().message;
        ASSERT_TRUE(switched->completion.isValid());
        EXPECT_EQ(renderer.getEffectivePresentationMode(), *alternate);
        ASSERT_TRUE(renderer.setPresentationMode(Mode::Fifo));
        const auto restored = renderer.beginFrame().and_then([&](auto&& frameScope) {
            return frameScope.render(view);
        });
        ASSERT_TRUE(restored) << restored.error().message;
        EXPECT_EQ(renderer.getEffectivePresentationMode(), Mode::Fifo);
        rendering::verifyCompletion(*context, restored->completion);
    }
    panda::test::expectNoLogErrors(records);
}

TEST(WindowRenderingSystem, ChangesMsaaForWindowAndOffscreenWithSubmittedFrames)
{
    auto records = panda::test::LogRecords {};
    auto capture = panda::test::ProcessSinkRegistration {records};
    {
        auto window = panda::tools::Window::create(rendering::renderExtent, "Panda runtime MSAA smoke");
        if (!window && panda::test::isGlfwPlatformUnavailable(window.error()))
        {
            GTEST_SKIP() << window.error().message;
        }
        ASSERT_TRUE(window) << window.error().message;
        auto context = panda::Engine::createWithSurface(*window, {.enableValidation = true});
        if (!context && context.error().code == panda::ErrorCode::Unsupported)
        {
            GTEST_SKIP() << context.error().message;
        }
        ASSERT_TRUE(context) << context.error().message;
        verifyRuntimeMsaa(*context);
    }
    panda::test::expectNoLogErrors(records);
}

TEST(WindowRenderingSystem, CapturesPresentedViewIntoOffscreenTarget)
{
    auto window = panda::tools::Window::create({160, 120}, "Panda capture smoke");
    if (!window && panda::test::isGlfwPlatformUnavailable(window.error()))
    {
        GTEST_SKIP() << "Native window platform unavailable: " << window.error().message;
    }
    ASSERT_TRUE(window.has_value());
    auto created = panda::Engine::createWithSurface(
        *window,
        {.applicationName = "Panda capture smoke", .enableValidation = true, .enableFramePerformanceSampling = true});
    if (!created && created.error().code == panda::ErrorCode::Unsupported)
    {
        GTEST_SKIP() << created.error().message;
    }
    ASSERT_TRUE(created.has_value()) << created.error().message;
    auto context = std::move(*created);
    auto target = rendering::createTestTarget(context);
    ASSERT_TRUE(target.has_value()) << target.error().message;
    auto offscreenTarget = rendering::createTestTarget(context);
    ASSERT_TRUE(offscreenTarget.has_value()) << offscreenTarget.error().message;
    auto other = panda::Engine::create();
    ASSERT_TRUE(other) << other.error().message;
    auto foreignTarget = rendering::createTestTarget(*other);
    ASSERT_TRUE(foreignTarget) << foreignTarget.error().message;
    const auto foreignCapture = windowRenderer(context).renderWithCapture(panda::RenderView {}, *foreignTarget);
    ASSERT_FALSE(foreignCapture);
    EXPECT_EQ(foreignCapture.error().code, panda::ErrorCode::InvalidArgument);
    const auto geometry = panda::test::makeTestTriangleGeometry();
    auto mesh = context.getResourceManager().createMeshFromGeometry(geometry);
    ASSERT_TRUE(mesh.has_value()) << mesh.error().message;
    auto batch = context.getSubmissionManager().createUploadBatch();
    ASSERT_TRUE(batch.has_value()) << batch.error().message;
    ASSERT_TRUE(batch->write(*mesh, geometry));
    ASSERT_TRUE(rendering::finishSceneMeshUpload(context, *batch));
    const auto camera = rendering::makeTestCamera(rendering::renderExtent);
    ASSERT_TRUE(camera.has_value()) << camera.error().message;
    auto view = panda::RenderView {.camera = *camera,
                                   .lights = {},
                                   .meshes = {},
                                   .environment = {},
                                   .skybox = {},
                                   .proceduralDraws = {}};
    const auto skybox = panda::test::createSkyboxFixture(context);
    if (!skybox && skybox.error().code == panda::ErrorCode::Unsupported)
    {
        GTEST_SKIP() << skybox.error().message;
    }
    ASSERT_TRUE(skybox.has_value()) << skybox.error().message;
    view.skybox = *skybox;
    auto draw = panda::MeshDraw {.mesh = *mesh, .shaderResources = {}};
    draw.material.model = panda::MaterialModel::Unlit;
    draw.material.renderFace = panda::RenderFace::Both;
    draw.material.baseColor = {0.0F, 1.0F, 0.0F, 0.5F};
    draw.material.alphaMode = panda::AlphaMode::Blend;
    view.meshes.push_back(draw);

    const auto frame = windowRenderer(context).renderWithCapture(view, *target);
    if (!frame && frame.error().code == panda::ErrorCode::Unsupported)
    {
        GTEST_SKIP() << frame.error().message;
    }
    ASSERT_TRUE(frame.has_value()) << frame.error().message;
    EXPECT_EQ(frame->status, panda::FrameResult::Status::Rendered);
    const auto pixels = context.getOffscreenRenderer().readPixels(*target, frame->completion);
    ASSERT_TRUE(pixels.has_value()) << pixels.error().message;
    EXPECT_EQ(pixels->extent, rendering::renderExtent);
    ASSERT_EQ(pixels->rgba.size(), static_cast<std::size_t>(rendering::renderExtent.x) * rendering::renderExtent.y * 4);
    const auto offscreenFrame =
        context.getOffscreenRenderer().beginFrame(*offscreenTarget).and_then([&](auto&& frameScope) {
            return frameScope.render(view);
        });
    ASSERT_TRUE(offscreenFrame.has_value()) << offscreenFrame.error().message;
    const auto offscreenPixels =
        context.getOffscreenRenderer().readPixels(*offscreenTarget, offscreenFrame->completion);
    ASSERT_TRUE(offscreenPixels.has_value()) << offscreenPixels.error().message;
    EXPECT_EQ(pixels->rgba, offscreenPixels->rgba);
    const auto center = ((static_cast<std::size_t>(rendering::renderExtent.y / 2U) * rendering::renderExtent.x) +
                         (rendering::renderExtent.x / 2U)) *
                        4U;
    EXPECT_GT(pixels->rgba.at(center + 1U), pixels->rgba.at(center));
    verifyOptionalPerformanceSample(context);
}

TEST(WindowRenderingSystem, ReportsSurfaceCreationFailures)
{
    auto window = panda::tools::Window::create({160, 120}, "Panda surface error smoke");
    if (!window && panda::test::isGlfwPlatformUnavailable(window.error()))
    {
        GTEST_SKIP() << "Native window platform unavailable: " << window.error().message;
    }
    ASSERT_TRUE(window.has_value());
    auto failing = FailingSurface {*window, false};
    const auto failed = panda::Engine::createWithSurface(failing);
    ASSERT_FALSE(failed.has_value());
    EXPECT_EQ(failed.error().code, panda::ErrorCode::BackendFailure);
    ASSERT_TRUE(failed.error().native.has_value());
    const auto native = failed.error().native.value_or(panda::NativeError {});
    EXPECT_EQ(native.api, "test surface");
    EXPECT_EQ(native.code, 17);

    auto nullSurface = FailingSurface {*window, true};
    const auto empty = panda::Engine::createWithSurface(nullSurface);
    ASSERT_FALSE(empty.has_value());
    EXPECT_EQ(empty.error().code, panda::ErrorCode::BackendFailure);
    EXPECT_NE(empty.error().message.find("null Vulkan surface"), std::string::npos);
}
