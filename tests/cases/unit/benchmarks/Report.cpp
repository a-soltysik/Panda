#include <gtest/gtest.h>

#include <chrono>
#include <nlohmann/json.hpp>  // IWYU pragma: keep
#include <nlohmann/json_fwd.hpp>
#include <optional>
#include <panda/EngineOptions.hpp>
#include <panda/rendering/SampleCount.hpp>
#include <panda/rendering/TextureFilteringPreset.hpp>
#include <panda_bench/Report.hpp>
#include <utility>

TEST(BenchmarkReport, SerializesSchemaMetadataAndPerFrameCpuAndGpuStatistics)
{
    auto report = panda_bench::Report {};
    report.revision = "123456789abc";
    report.operatingSystem = "Test OS";
    report.compiler = "Test compiler";
    report.buildMode = "Debug";
    report.cpuModel = "Test CPU";
    report.gpuModel = "Test GPU";
    report.driver = panda_bench::DriverReport {.name = "Test driver", .info = "Version 1.2.3", .version = 123};
    report.vulkanApiVersion = 0x00403000;
    report.requestedWindowWidth = 1920;
    report.requestedWindowHeight = 1080;
    report.requestedLightCount = 200;
    report.requestedShadowedLightCount = 65;
    report.requestedPresentationMode = panda::EngineOptions::PresentationMode::Mailbox;
    report.requestedSampleCount = panda::rendering::SampleCount::Four;
    report.requestedTextureFilteringPreset = panda::rendering::TextureFilteringPreset::Anisotropic8x;
    report.requestedWarmup = std::chrono::seconds {2};
    report.requestedMeasurement = std::chrono::seconds {4};
    report.requestedRuns = 1;
    auto run = panda_bench::RunReport {};
    run.runIndex = 1;
    run.framebufferWidth = 1920;
    run.framebufferHeight = 1080;
    run.effectiveSampleCount = 4;
    run.effectiveAnisotropy = 6.0F;
    run.effectivePresentationMode = panda::EngineOptions::PresentationMode::Mailbox;
    run.startupDuration = std::chrono::nanoseconds {10};
    run.completionWaitDuration = std::chrono::nanoseconds {20};
    run.sampleDrainDuration = std::chrono::nanoseconds {30};
    run.teardownDuration = std::chrono::nanoseconds {40};
    run.measurementSubmittedFrames = 2;
    run.frameSamples = {
        {.frameIndex = 7,
         .cpuFrameDuration = std::chrono::nanoseconds {150},
         .gpuExecutionDuration = std::chrono::nanoseconds {100},
         .cpuPresentDuration = std::chrono::nanoseconds {30},
         .cpuFrameSlotWaitDuration = std::chrono::nanoseconds {12},
         .cpuAcquireDuration = std::nullopt,
         .cpuImageWaitDuration = std::nullopt,
         .gpuShadowDuration = std::chrono::nanoseconds {40},
         .gpuCameraAndOutputDuration = std::chrono::nanoseconds {60}},
        {.frameIndex = 8,
         .cpuFrameDuration = std::chrono::nanoseconds {250},
         .gpuExecutionDuration = std::chrono::nanoseconds {200},
         .cpuPresentDuration = std::nullopt,
         .cpuFrameSlotWaitDuration = std::nullopt,
         .cpuAcquireDuration = std::nullopt,
         .cpuImageWaitDuration = std::nullopt}
    };
    report.runs.push_back(std::move(run));

    const auto json = nlohmann::json::parse(panda_bench::serialize(report));

    EXPECT_EQ(json.at("profile"), "smoke");
    EXPECT_EQ(json.at("workload"), "renderStaticColoredScene");
    EXPECT_EQ(json.at("code").at("revision"), "123456789abc");
    EXPECT_FALSE(json.at("code").contains("dirtyAtConfigure"));
    EXPECT_EQ(json.at("environment").at("cpuModel"), "Test CPU");
    EXPECT_EQ(json.at("environment").at("gpuModel"), "Test GPU");
    EXPECT_EQ(json.at("environment").at("driver").at("name"), "Test driver");
    EXPECT_EQ(json.at("environment").at("driver").at("info"), "Version 1.2.3");
    EXPECT_EQ(json.at("environment").at("driver").at("version"), 123);
    EXPECT_EQ(json.at("settings").at("requestedWindowExtent").at("width"), 1920);
    EXPECT_EQ(json.at("settings").at("requestedWindowExtent").at("height"), 1080);
    EXPECT_EQ(json.at("settings").at("requestedLightCount"), 200);
    EXPECT_EQ(json.at("settings").at("requestedShadowedLightCount"), 65);
    EXPECT_EQ(json.at("settings").at("requestedPresentationMode"), "mailbox");
    EXPECT_EQ(json.at("settings").at("requestedSampleCount"), 4);
    EXPECT_EQ(json.at("settings").at("requestedTextureFilteringPreset"), "anisotropic-8x");
    EXPECT_EQ(json.at("settings").at("requestedMeasurementNanoseconds"), 4'000'000'000LL);
    EXPECT_EQ(json.at("runs").size(), 1U);
    EXPECT_EQ(json.at("runs").at(0).at("effectiveFramebufferExtent").at("width"), 1920);
    EXPECT_EQ(json.at("runs").at(0).at("effectiveSampleCount"), 4);
    EXPECT_FLOAT_EQ(json.at("runs").at(0).at("effectiveAnisotropy").get<float>(), 6.0F);
    EXPECT_EQ(json.at("runs").at(0).at("effectivePresentationMode"), "mailbox");
    EXPECT_EQ(json.at("runs").at(0).at("completionWaitDurationNanoseconds"), 20);
    EXPECT_EQ(json.at("runs").at(0).at("sampleDrainDurationNanoseconds"), 30);
    EXPECT_EQ(json.at("runs").at(0).at("cpuFrameDurationStatistics").at("p50Nanoseconds"), 150);
    EXPECT_EQ(json.at("runs").at(0).at("cpuFrameDurationStatistics").at("p95Nanoseconds"), 250);
    EXPECT_EQ(json.at("runs").at(0).at("gpuExecutionDurationStatistics").at("p50Nanoseconds"), 100);
    EXPECT_EQ(json.at("runs").at(0).at("gpuExecutionDurationStatistics").at("p95Nanoseconds"), 200);
    EXPECT_EQ(json.at("runs").at(0).at("gpuShadowDurationStatistics").at("p95Nanoseconds"), 40);
    EXPECT_EQ(json.at("runs").at(0).at("gpuCameraAndOutputDurationStatistics").at("p95Nanoseconds"), 60);
    EXPECT_EQ(json.at("runs").at(0).at("frameSamples").size(), 2U);
    EXPECT_EQ(json.at("runs").at(0).at("frameSamples").at(0).at("cpuFrameDurationNanoseconds"), 150);
    EXPECT_EQ(json.at("runs").at(0).at("frameSamples").at(0).at("gpuExecutionDurationNanoseconds"), 100);
    EXPECT_EQ(json.at("runs").at(0).at("frameSamples").at(0).at("cpuPresentDurationNanoseconds"), 30);
    EXPECT_EQ(json.at("runs").at(0).at("frameSamples").at(0).at("cpuFrameSlotWaitDurationNanoseconds"), 12);
    EXPECT_TRUE(json.at("runs").at(0).at("frameSamples").at(1).at("cpuPresentDurationNanoseconds").is_null());
    EXPECT_EQ(json.at("outcome").at("status"), "complete");
}

TEST(BenchmarkReport, AggregatesSamplesAndKeepsWorstRunSeparate)
{
    auto report = panda_bench::Report {};
    auto first = panda_bench::RunReport {};
    first.frameSamples = {
        {.frameIndex = 0,
         .cpuFrameDuration = std::chrono::nanoseconds {10},
         .gpuExecutionDuration = std::chrono::nanoseconds {100},
         .cpuPresentDuration = std::nullopt,
         .cpuFrameSlotWaitDuration = std::nullopt,
         .cpuAcquireDuration = std::nullopt,
         .cpuImageWaitDuration = std::nullopt},
        {.frameIndex = 1,
         .cpuFrameDuration = std::chrono::nanoseconds {20},
         .gpuExecutionDuration = std::chrono::nanoseconds {200},
         .cpuPresentDuration = std::nullopt,
         .cpuFrameSlotWaitDuration = std::nullopt,
         .cpuAcquireDuration = std::nullopt,
         .cpuImageWaitDuration = std::nullopt}
    };
    auto second = panda_bench::RunReport {};
    second.frameSamples = {
        {.frameIndex = 0,
         .cpuFrameDuration = std::chrono::nanoseconds {30},
         .gpuExecutionDuration = std::chrono::nanoseconds {50},
         .cpuPresentDuration = std::nullopt,
         .cpuFrameSlotWaitDuration = std::nullopt,
         .cpuAcquireDuration = std::nullopt,
         .cpuImageWaitDuration = std::nullopt}
    };
    report.runs = {first, second, panda_bench::RunReport {}};
    const auto json = nlohmann::json::parse(panda_bench::serialize(report));
    const auto& aggregate = json.at("aggregate");
    EXPECT_EQ(aggregate.at("pooledCpuFrameDurationStatistics").at("sampleCount"), 3);
    EXPECT_EQ(aggregate.at("pooledCpuFrameDurationStatistics").at("p50Nanoseconds"), 20);
    EXPECT_EQ(aggregate.at("worstRunCpuP95Nanoseconds"), 30);
    EXPECT_EQ(aggregate.at("worstRunGpuP95Nanoseconds"), 200);
    const auto empty = nlohmann::json::parse(panda_bench::serialize(panda_bench::Report {}));
    EXPECT_TRUE(empty.at("aggregate").at("worstRunCpuP95Nanoseconds").is_null());
    EXPECT_TRUE(empty.at("aggregate").at("pooledGpuExecutionDurationStatistics").is_null());
}

TEST(BenchmarkReport, DoesNotPoolRunsWithDifferentEffectiveSettings)
{
    auto first = panda_bench::RunReport {};
    first.framebufferWidth = 1920;
    first.frameSamples = {
        {.frameIndex = 0,
         .cpuFrameDuration = std::chrono::nanoseconds {10},
         .gpuExecutionDuration = std::chrono::nanoseconds {20},
         .cpuPresentDuration = std::nullopt,
         .cpuFrameSlotWaitDuration = std::nullopt,
         .cpuAcquireDuration = std::nullopt,
         .cpuImageWaitDuration = std::nullopt}
    };
    auto second = first;
    second.framebufferWidth = 1280;
    auto report = panda_bench::Report {};
    report.runs = {first, second};
    const auto json = nlohmann::json::parse(panda_bench::serialize(report));
    EXPECT_TRUE(json.at("aggregate").is_null());
    EXPECT_EQ(json.at("runs").size(), 2U);
}

TEST(BenchmarkReport, RecordsTheParticleWorkloadAndRequestedCount)
{
    auto report = panda_bench::Report {};
    report.profileName = "gpu-particles";
    report.workloadName = "renderGpuParticles";
    report.requestedParticleCount = 100'000;

    const auto json = nlohmann::json::parse(panda_bench::serialize(report));

    EXPECT_EQ(json.at("profile"), "gpu-particles");
    EXPECT_EQ(json.at("workload"), "renderGpuParticles");
    EXPECT_EQ(json.at("settings").at("requestedParticleCount"), 100'000);
}

TEST(BenchmarkReport, OmitsEnvironmentValuesThatWereNotCollected)
{
    const auto json = nlohmann::json::parse(panda_bench::serialize(panda_bench::Report {}));
    const auto& environment = json.at("environment");

    EXPECT_EQ(json.at("workload"), "renderStaticColoredScene");
    EXPECT_EQ(json.at("settings").at("requestedLightCount"), 0);
    EXPECT_EQ(json.at("settings").at("requestedShadowedLightCount"), 0);
    EXPECT_EQ(json.at("settings").at("requestedPresentationMode"), "fifo");
    EXPECT_TRUE(json.at("runs").empty());
    EXPECT_FALSE(environment.contains("cpuModel"));
    EXPECT_FALSE(environment.contains("gpuModel"));
    EXPECT_FALSE(environment.contains("driver"));
    EXPECT_FALSE(environment.contains("vulkanApiVersion"));
}
