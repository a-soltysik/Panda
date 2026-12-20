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
#include <panda/Error.hpp>
#include <panda/rendering/FrameResult.hpp>
#include <panda/rendering/OffscreenTarget.hpp>
#include <panda/rendering/RenderView.hpp>
#include <panda/rendering/SampleCount.hpp>
#include <panda/rendering/WindowRenderer.hpp>
#include <panda/resources/Mesh.hpp>
#include <panda/resources/Texture.hpp>
#include <panda/submission/CompletionPoint.hpp>
#include <panda/submission/UploadBatch.hpp>
#include <panda/vulkan/WindowSurface.hpp>
#include <panda/window/Window.hpp>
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

class SuspensibleSurface final : public panda::vulkan::WindowSurface
{
public:
    explicit SuspensibleSurface(panda::window::Window& window)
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
    panda::window::Window& _window;
    bool _suspended {false};
};

class FailingSurface final : public panda::vulkan::WindowSurface
{
public:
    explicit FailingSurface(panda::window::Window& window, bool returnNull)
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
    panda::window::Window& _window;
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

auto windowRenderer(const panda::Engine& context) -> const panda::rendering::WindowRenderer&
{
    return context.getWindowRenderer();
}

void verifySampleCountSwitches(const std::vector<panda::rendering::SampleCount>& supported,
                               panda::rendering::PresentationStatus expectedPresentation,
                               panda::rendering::RenderView& view,
                               const auto& render)
{
    using Count = panda::rendering::SampleCount;
    ASSERT_NE(std::ranges::find(supported, Count::One), supported.end());
    for (const auto requested : {Count::Four, Count::Four, Count::Two, Count::One, Count::Four})
    {
        view.requestedSampleCount = requested;
        const auto expected = std::ranges::max(supported | std::views::filter([&](auto count) {
                                                   return count <= requested;
                                               }));
        const auto frame = render(view);
        ASSERT_TRUE(frame) << frame.error().message;
        ASSERT_TRUE(frame->presentation);
        EXPECT_EQ(*frame->presentation, expectedPresentation);
        ASSERT_TRUE(frame->submission);
        EXPECT_TRUE(frame->submission->completion.isValid());
        EXPECT_EQ(frame->submission->effectiveSampleCount, expected);
    }
}

void verifyCaptureSampleCount(const panda::Engine& context,
                              panda::rendering::RenderView& view,
                              const panda::rendering::OffscreenTarget& target)
{
    view.requestedSampleCount = panda::rendering::SampleCount::One;
    const auto captured = context.getWindowRenderer().beginFrame(target).and_then([&](auto&& scope) {
        return scope.render(view);
    });
    if (captured)
    {
        ASSERT_TRUE(captured->presentation) << captured->presentation.error().message;
        ASSERT_TRUE(captured->submission);
        EXPECT_EQ(captured->submission->effectiveSampleCount, panda::rendering::SampleCount::One);
        rendering::verifyCompletion(context, captured->submission->completion);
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
    const auto supportedCounts = context.getSupportedSampleCounts();
    ASSERT_TRUE(supportedCounts) << supportedCounts.error().message;
    const auto meshes = rendering::createUploadedCubeGroundAndCompactTriangle(context);
    ASSERT_TRUE(meshes) << meshes.error().message;
    auto view = rendering::makeCubeAndGroundView(rendering::renderExtent, *meshes);
    ASSERT_TRUE(view) << view.error().message;
    const auto target = rendering::createTestTarget(context);
    ASSERT_TRUE(target) << target.error().message;

    verifySampleCountSwitches(*supportedCounts,
                              panda::rendering::PresentationStatus::Presented,
                              *view,
                              [&](const panda::rendering::RenderView& input) {
                                  return renderer.beginFrame().and_then([&](auto&& frameScope) {
                                      return frameScope.render(input);
                                  });
                              });
    verifySampleCountSwitches(*supportedCounts,
                              panda::rendering::PresentationStatus::NotApplicable,
                              *view,
                              [&](const panda::rendering::RenderView& input) {
                                  return offscreenRenderer.beginFrame(*target).and_then([&](auto&& frameScope) {
                                      return frameScope.render(input);
                                  });
                              });
    verifyCaptureSampleCount(context, *view, *target);
    const auto supportedCountsAfterFrames = context.getSupportedSampleCounts();
    ASSERT_TRUE(supportedCountsAfterFrames) << supportedCountsAfterFrames.error().message;
    EXPECT_EQ(*supportedCountsAfterFrames, *supportedCounts);
}

}

TEST(WindowRenderingSystem, CreatesValidatedSurfaceAndDevice)
{
    auto window = panda::window::Window::create({160, 120}, "Panda Vulkan window smoke");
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
        return frameScope.render(panda::rendering::RenderView {});
    });
    ASSERT_TRUE(beforeMove);
    auto movedEngine = std::move(*context);
    EXPECT_EQ(&windowRenderer(movedEngine), windowRendererBeforeMove);
    rendering::verifyCompletion(movedEngine, beforeMove->submission->completion);
    EXPECT_FALSE(context->isValid());
    EXPECT_EQ(&movedEngine.getWindowRenderer(), windowRendererBeforeMove);
    for (auto index = 0; index < 3; ++index)
    {
        ASSERT_TRUE(window->pollEvents().has_value());
        const auto frame = windowRenderer(movedEngine).beginFrame().and_then([&](auto&& frameScope) {
            return frameScope.render(panda::rendering::RenderView {});
        });
        ASSERT_TRUE(frame.has_value()) << frame.error().message;
        ASSERT_TRUE(frame->presentation);
        EXPECT_EQ(*frame->presentation, panda::rendering::PresentationStatus::Presented);
        rendering::verifyCompletion(movedEngine, frame->submission->completion);
    }
    ASSERT_TRUE(window->setSize({240, 180}).has_value());
    ASSERT_TRUE(window->pollEvents().has_value());
    const auto resized = windowRenderer(movedEngine).beginFrame().and_then([&](auto&& frameScope) {
        return frameScope.render(panda::rendering::RenderView {});
    });
    ASSERT_TRUE(resized.has_value()) << resized.error().message;
    ASSERT_TRUE(resized->presentation);
    EXPECT_EQ(*resized->presentation, panda::rendering::PresentationStatus::Presented);
    EXPECT_TRUE(resized->submission->completion.isValid());

    auto captureTarget = rendering::createTestTarget(movedEngine);
    ASSERT_TRUE(captureTarget.has_value()) << captureTarget.error().message;
    const auto emptyTargetCapture = windowRenderer(movedEngine).beginFrame(panda::rendering::OffscreenTarget {});
    ASSERT_FALSE(emptyTargetCapture);
    EXPECT_EQ(emptyTargetCapture.error().code, panda::ErrorCode::InvalidArgument);
    auto invalidCaptureView = panda::rendering::RenderView {};
    invalidCaptureView.camera.viewProjection = glm::mat4 {0.0F};
    const auto invalidViewCapture = windowRenderer(movedEngine).beginFrame(*captureTarget).and_then([&](auto&& scope) {
        return scope.render(invalidCaptureView);
    });
    ASSERT_FALSE(invalidViewCapture);
    EXPECT_EQ(invalidViewCapture.error().code, panda::ErrorCode::InvalidArgument);
    const auto invalidWindowFrame = windowRenderer(movedEngine).beginFrame().and_then([&](auto&& frameScope) {
        return frameScope.render(invalidCaptureView);
    });
    ASSERT_FALSE(invalidWindowFrame);
    EXPECT_EQ(invalidWindowFrame.error().code, panda::ErrorCode::InvalidArgument);

    {
        auto offscreenScope = movedEngine.getOffscreenRenderer().beginFrame(*captureTarget);
        ASSERT_TRUE(offscreenScope) << offscreenScope.error().message;
        const auto blockedWindowScope = windowRenderer(movedEngine).beginFrame();
        ASSERT_FALSE(blockedWindowScope);
        EXPECT_EQ(blockedWindowScope.error().code, panda::ErrorCode::ResourcesInUse);
    }
    {
        const auto releasedWindowScope = windowRenderer(movedEngine).beginFrame();
        ASSERT_TRUE(releasedWindowScope) << releasedWindowScope.error().message;
    }

    // Native iconification is asynchronous and may be ignored by a window manager.
    // The surface reports the same zero framebuffer state deterministically.
    surface.setSuspended(true);
    const auto suspended = windowRenderer(movedEngine).beginFrame().and_then([&](auto&& frameScope) {
        return frameScope.render(panda::rendering::RenderView {});
    });
    ASSERT_TRUE(suspended.has_value());
    ASSERT_TRUE(suspended->presentation);
    EXPECT_EQ(*suspended->presentation, panda::rendering::PresentationStatus::Suspended);
    EXPECT_FALSE(suspended->submission.has_value());
    const auto suspendedCapture = windowRenderer(movedEngine).beginFrame(*captureTarget).and_then([&](auto&& scope) {
        return scope.render(panda::rendering::RenderView {});
    });
    ASSERT_TRUE(suspendedCapture.has_value()) << suspendedCapture.error().message;
    ASSERT_TRUE(suspendedCapture->presentation);
    EXPECT_EQ(*suspendedCapture->presentation, panda::rendering::PresentationStatus::Suspended);
    EXPECT_FALSE(suspendedCapture->submission.has_value());

    surface.setSuspended(false);
    const auto restored = windowRenderer(movedEngine).beginFrame().and_then([&](auto&& frameScope) {
        return frameScope.render(panda::rendering::RenderView {});
    });
    ASSERT_TRUE(restored.has_value()) << restored.error().message;
    ASSERT_TRUE(restored->presentation);
    EXPECT_EQ(*restored->presentation, panda::rendering::PresentationStatus::Presented);
    EXPECT_TRUE(restored->submission->completion.isValid());
}

namespace
{
auto resizeAndRenderWindow(panda::window::Window& window, const panda::Engine& engine, glm::uvec2 previousExtent)
    -> panda::Result<panda::rendering::FrameResult>
{
    if (const auto resized = window.setSize({240, 180}); !resized)
    {
        return std::unexpected {resized.error()};
    }
    if (const auto polled = window.pollEvents(); !polled)
    {
        return std::unexpected {polled.error()};
    }
    const auto resizedExtent = window.getFramebufferExtent();
    if (!resizedExtent)
    {
        return std::unexpected {resizedExtent.error()};
    }
    EXPECT_NE(*resizedExtent, previousExtent);
    return engine.getWindowRenderer().beginFrame().and_then([](auto&& scope) {
        return scope.render(panda::rendering::RenderView {});
    });
}
}

TEST(WindowRenderingSystem, ResizesInsideRunLoopCallbackBeforeWindowPresentation)
{
    auto window = panda::window::Window::create({160, 120}, "Panda callback resize smoke");
    if (!window && panda::test::isGlfwPlatformUnavailable(window.error()))
    {
        GTEST_SKIP() << window.error().message;
    }
    ASSERT_TRUE(window) << window.error().message;
    auto created = panda::Engine::createWithSurface(*window, {.enableValidation = true});
    if (!created && created.error().code == panda::ErrorCode::Unsupported)
    {
        GTEST_SKIP() << created.error().message;
    }
    ASSERT_TRUE(created) << created.error().message;
    auto engine = std::move(*created);
    auto rendered = std::optional<panda::rendering::FrameResult> {};
    auto callbackCount = 0U;

    const auto loop =
        window->runLoop([&](panda::window::Window::FrameInfo info) -> panda::Result<panda::window::Window::LoopAction> {
            ++callbackCount;
            auto frame = resizeAndRenderWindow(*window, engine, info.framebufferExtent);
            if (!frame)
            {
                return std::unexpected {frame.error()};
            }
            rendered = std::move(*frame);
            return panda::window::Window::LoopAction::Stop;
        });

    ASSERT_TRUE(loop) << loop.error().message;
    EXPECT_EQ(callbackCount, 1U);
    ASSERT_TRUE(rendered);
    ASSERT_TRUE(rendered->submission);
    ASSERT_TRUE(rendered->presentation) << rendered->presentation.error().message;
    EXPECT_EQ(*rendered->presentation, panda::rendering::PresentationStatus::Presented);
}

TEST(WindowRenderingSystem, RendersImGuiThroughTheWindowPlatform)
{
    auto records = panda::test::LogRecords {};
    auto capture = panda::test::ProcessSinkRegistration {records};
    {
        auto window = panda::window::Window::create(rendering::renderExtent, "Panda ImGui window smoke");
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

        {
            auto abandoned = engine.getWindowRenderer().beginFrame();
            ASSERT_TRUE(abandoned) << abandoned.error().message;
            ImGui::SetCurrentContext(&abandoned->getImGuiContext());
            ImGui::Begin("discarded window UI");
            ImGui::TextUnformatted("This frame is discarded");
            ImGui::End();
        }

        auto started = engine.getWindowRenderer().beginFrame(*captureTarget);
        ASSERT_TRUE(started) << started.error().message;
        const auto nested = engine.getWindowRenderer().beginFrame();
        ASSERT_FALSE(nested);
        EXPECT_EQ(nested.error().code, panda::ErrorCode::ResourcesInUse);
        const auto crossRenderer = engine.getOffscreenRenderer().beginFrame(*captureTarget);
        ASSERT_FALSE(crossRenderer);
        EXPECT_EQ(crossRenderer.error().code, panda::ErrorCode::ResourcesInUse);
        ASSERT_TRUE(engine.getFeatures().imguiEnabled);
        auto frame = std::move(*started);
        const auto nestedAfterMove = engine.getOffscreenRenderer().beginFrame(*captureTarget);
        ASSERT_FALSE(nestedAfterMove);
        EXPECT_EQ(nestedAfterMove.error().code, panda::ErrorCode::ResourcesInUse);
        ImGui::SetCurrentContext(&frame.getImGuiContext());
        ImGui::Begin("window UI");
        ImGui::TextUnformatted("Rendered with platform input");
        ImGui::End();
        ImGui::GetForegroundDrawList()->AddLine({2.0F, 2.0F}, {48.0F, 32.0F}, IM_COL32(64, 255, 32, 255), 2.0F);

        const auto rendered = frame.render(panda::rendering::RenderView {});
        ASSERT_TRUE(rendered) << rendered.error().message;
        ASSERT_TRUE(rendered->presentation);
        EXPECT_EQ(*rendered->presentation, panda::rendering::PresentationStatus::Presented);
        ASSERT_TRUE(rendered->submission);
        ASSERT_NE(ImGui::GetDrawData(), nullptr);
        EXPECT_GT(ImGui::GetDrawData()->CmdListsCount, 0);
        const auto capturePixels = panda::test::rendering::readRenderedImage(engine.getSubmissionManager(),
                                                                             engine.getOffscreenRenderer(),
                                                                             *captureTarget,
                                                                             rendered->submission->completion);
        ASSERT_TRUE(capturePixels) << capturePixels.error().message;
        auto comparisonTarget = rendering::createTestTarget(engine);
        ASSERT_TRUE(comparisonTarget) << comparisonTarget.error().message;
        const auto offscreen = engine.getOffscreenRenderer().beginFrame(*comparisonTarget).and_then([](auto&& scope) {
            return scope.render(panda::rendering::RenderView {});
        });
        ASSERT_TRUE(offscreen) << offscreen.error().message;
        ASSERT_TRUE(offscreen->submission);
        const auto comparisonPixels = panda::test::rendering::readRenderedImage(engine.getSubmissionManager(),
                                                                                engine.getOffscreenRenderer(),
                                                                                *comparisonTarget,
                                                                                offscreen->submission->completion);
        ASSERT_TRUE(comparisonPixels) << comparisonPixels.error().message;
        EXPECT_EQ(capturePixels->rgba, comparisonPixels->rgba);
        const auto afterRender = engine.getOffscreenRenderer().beginFrame(*captureTarget);
        ASSERT_TRUE(afterRender) << afterRender.error().message;
    }
    panda::test::expectNoLogErrors(records);
}

TEST(WindowRenderingSystem, ChangesPresentationModeWithSubmittedFrames)
{
    using Mode = panda::EngineOptions::PresentationMode;
    auto records = panda::test::LogRecords {};
    auto capture = panda::test::ProcessSinkRegistration {records};
    {
        auto window = panda::window::Window::create(rendering::renderExtent, "Panda presentation mode smoke");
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

        const auto view = panda::rendering::RenderView {};
        const auto initial = renderer.beginFrame().and_then([&](auto&& frameScope) {
            return frameScope.render(view);
        });
        ASSERT_TRUE(initial) << initial.error().message;
        ASSERT_TRUE(initial->submission->completion.isValid());
        ASSERT_TRUE(renderer.requestPresentationMode(*alternate));
        EXPECT_EQ(renderer.getRequestedPresentationMode(), *alternate);
        EXPECT_EQ(renderer.getEffectivePresentationMode(), Mode::Fifo);
        const auto target = rendering::createTestTarget(*context);
        ASSERT_TRUE(target) << target.error().message;
        const auto offscreen = context->getOffscreenRenderer().beginFrame(*target).and_then([&](auto&& frameScope) {
            return frameScope.render(view);
        });
        ASSERT_TRUE(offscreen) << offscreen.error().message;
        ASSERT_TRUE(offscreen->presentation);
        EXPECT_EQ(*offscreen->presentation, panda::rendering::PresentationStatus::NotApplicable);
        EXPECT_EQ(renderer.getEffectivePresentationMode(), Mode::Fifo);

        const auto switched = renderer.beginFrame().and_then([&](auto&& frameScope) {
            return frameScope.render(view);
        });
        ASSERT_TRUE(switched) << switched.error().message;
        ASSERT_TRUE(switched->submission->completion.isValid());
        EXPECT_EQ(renderer.getEffectivePresentationMode(), *alternate);
        ASSERT_TRUE(renderer.requestPresentationMode(Mode::Fifo));
        const auto restored = renderer.beginFrame().and_then([&](auto&& frameScope) {
            return frameScope.render(view);
        });
        ASSERT_TRUE(restored) << restored.error().message;
        EXPECT_EQ(renderer.getEffectivePresentationMode(), Mode::Fifo);
        rendering::verifyCompletion(*context, restored->submission->completion);
    }
    panda::test::expectNoLogErrors(records);
}

TEST(WindowRenderingSystem, ChangesMsaaForWindowAndOffscreenWithSubmittedFrames)
{
    auto records = panda::test::LogRecords {};
    auto capture = panda::test::ProcessSinkRegistration {records};
    {
        auto window = panda::window::Window::create(rendering::renderExtent, "Panda runtime MSAA smoke");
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
    auto window = panda::window::Window::create({160, 120}, "Panda capture smoke");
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
    const auto foreignCapture = windowRenderer(context).beginFrame(*foreignTarget);
    ASSERT_FALSE(foreignCapture);
    EXPECT_EQ(foreignCapture.error().code, panda::ErrorCode::InvalidArgument);
    const auto geometry = panda::test::makeTestTriangleGeometry();
    auto mesh = context.getResourceManager().createMeshForGeometry(geometry);
    ASSERT_TRUE(mesh.has_value()) << mesh.error().message;
    auto batch = context.getSubmissionManager().createUploadBatch();
    ASSERT_TRUE(batch.write(*mesh, geometry));
    ASSERT_TRUE(rendering::finishSceneMeshUpload(context, batch));
    const auto camera = rendering::makeTestCamera(rendering::renderExtent);
    ASSERT_TRUE(camera.has_value()) << camera.error().message;
    auto view = panda::rendering::RenderView {.camera = *camera,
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
    auto draw = panda::rendering::MeshDraw {.mesh = *mesh, .shaderResources = {}};
    draw.material.model = panda::rendering::MaterialModel::Unlit;
    draw.material.renderFace = panda::rendering::RenderFace::Both;
    draw.material.baseColor = {0.0F, 1.0F, 0.0F, 0.5F};
    draw.material.alphaMode = panda::rendering::AlphaMode::Blend;
    view.meshes.push_back(draw);

    const auto frame = windowRenderer(context).beginFrame(*target).and_then([&](auto&& scope) {
        return scope.render(view);
    });
    if (!frame && frame.error().code == panda::ErrorCode::Unsupported)
    {
        GTEST_SKIP() << frame.error().message;
    }
    ASSERT_TRUE(frame.has_value()) << frame.error().message;
    ASSERT_TRUE(frame->presentation);
    EXPECT_EQ(*frame->presentation, panda::rendering::PresentationStatus::Presented);
    const auto pixels = panda::test::rendering::readRenderedImage(context.getSubmissionManager(),
                                                                  context.getOffscreenRenderer(),
                                                                  *target,
                                                                  frame->submission->completion);
    ASSERT_TRUE(pixels.has_value()) << pixels.error().message;
    EXPECT_EQ(pixels->extent, rendering::renderExtent);
    ASSERT_EQ(pixels->rgba.size(), static_cast<std::size_t>(rendering::renderExtent.x) * rendering::renderExtent.y * 4);
    const auto offscreenFrame =
        context.getOffscreenRenderer().beginFrame(*offscreenTarget).and_then([&](auto&& frameScope) {
            return frameScope.render(view);
        });
    ASSERT_TRUE(offscreenFrame.has_value()) << offscreenFrame.error().message;
    const auto offscreenPixels = panda::test::rendering::readRenderedImage(context.getSubmissionManager(),
                                                                           context.getOffscreenRenderer(),
                                                                           *offscreenTarget,
                                                                           offscreenFrame->submission->completion);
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
    auto window = panda::window::Window::create({160, 120}, "Panda surface error smoke");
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
