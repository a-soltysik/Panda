#include <cuda_runtime.h>
#include <cuda_runtime_api.h>
#include <driver_types.h>
#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <expected>
#include <memory>
#include <panda/Engine.hpp>
#include <panda/EngineOptions.hpp>
#include <panda/Error.hpp>
#include <panda/cuda/Cuda.hpp>
#include <panda/cuda/Session.hpp>
#include <panda/cuda/SharedBuffer.hpp>
#include <panda/diagnostics/log/Logger.hpp>
#include <panda/resources/Buffer.hpp>
#include <span>
#include <utility>

#include "LogCapture.hpp"
#include "VulkanBufferReadback.hpp"

namespace
{
using Tag = std::array<std::byte, 4>;
using Observations = std::array<std::byte, 8>;

auto reverseOnCuda(cudaStream_t stream, std::span<std::byte, 4> buffer, std::span<std::byte, 4> scratch)
    -> panda::Result<void>
{
    const auto copied =
        cudaMemcpyAsync(scratch.data(), buffer.data(), scratch.size(), cudaMemcpyDeviceToDevice, stream);
    if (copied != cudaSuccess)
    {
        return std::unexpected {panda::makeError(panda::ErrorCode::BackendFailure, cudaGetErrorString(copied))};
    }
    for (auto index = std::size_t {0}; index < buffer.size(); ++index)
    {
        const auto written = cudaMemcpyAsync(buffer.subspan(index, 1).data(),
                                             scratch.subspan(buffer.size() - index - 1, 1).data(),
                                             1,
                                             cudaMemcpyDeviceToDevice,
                                             stream);
        if (written != cudaSuccess)
        {
            return std::unexpected {panda::makeError(panda::ErrorCode::BackendFailure, cudaGetErrorString(written))};
        }
    }
    return {};
}

void uploadTag(const panda::Engine& context, const panda::cuda::SharedBuffer& buffer, const Tag& tag)
{
    auto upload = context.getSubmissionManager().createUploadBatch();
    ASSERT_TRUE(upload.write(buffer.getBuffer(), 0, tag));
    ASSERT_TRUE(upload.submit());
}

void queueTaggedPass(panda::Engine& context,
                     panda::cuda::SharedBuffer& buffer,
                     panda::test::VulkanBufferReadback& readback,
                     std::span<std::byte, 4> scratch,
                     const Tag& tag)
{
    ASSERT_NO_FATAL_FAILURE(uploadTag(context, buffer, tag));
    auto& external = context.getExternalBufferManager();
    auto released = external.releaseToExternal(buffer.getBuffer());
    ASSERT_TRUE(released) << released.error().message;
    const auto submitted = buffer.submitWork(*released, [&](auto stream, auto* deviceBuffer, auto) {
        return reverseOnCuda(stream, std::span<std::byte, 4> {deviceBuffer, 4}, scratch);
    });
    ASSERT_TRUE(submitted) << submitted.error().message;
    const auto acquired = external.acquireFromExternal(*released);
    ASSERT_TRUE(acquired) << acquired.error().message;
    ASSERT_TRUE(submitted->workResult) << submitted->workResult.error().message;
    ASSERT_TRUE(readback.submitCopy());
}

void exerciseBuffer(panda::Engine& context,
                    panda::cuda::Session& session,
                    std::span<std::byte, 4> scratch,
                    Observations& observed)
{
    auto external = context.getExternalBufferManager().createBuffer(
        {.sizeBytes = 4,
         .usage = ::panda::resources::BufferUsage::Storage | ::panda::resources::BufferUsage::TransferSource |
                  ::panda::resources::BufferUsage::TransferDestination});
    ASSERT_TRUE(external) << external.error().message;
    auto buffer = session.importBuffer(std::move(*external));
    ASSERT_TRUE(buffer) << buffer.error().message;
    auto readback = panda::test::VulkanBufferReadback::create(context, buffer->getBuffer());
    ASSERT_TRUE(readback) << readback.error().message;
    const auto first = Tag {std::byte {0x12}, std::byte {0x34}, std::byte {0x56}, std::byte {0x78}};
    const auto second = Tag {std::byte {0x87}, std::byte {0x65}, std::byte {0x43}, std::byte {0x21}};
    for (const auto& tag : std::array {first, second})
    {
        queueTaggedPass(context, *buffer, **readback, scratch, tag);
        if (testing::Test::HasFatalFailure())
        {
            return;
        }
    }
    const auto result = (*readback)->read();
    ASSERT_TRUE(result) << result.error().message;
    observed = *result;
}

void exerciseWithScratch(panda::Engine& context, panda::cuda::Session& session, Observations& observed)
{
    auto releaseScratch = [](std::byte* memory) {
        EXPECT_EQ(cudaFree(memory), cudaSuccess);
    };
    std::byte* memory {};
    ASSERT_EQ(cudaMalloc(&memory, 4), cudaSuccess);
    auto owner = std::unique_ptr<std::byte, decltype(releaseScratch)> {memory, releaseScratch};
    ASSERT_NO_FATAL_FAILURE(exerciseBuffer(context, session, std::span<std::byte, 4> {owner.get(), 4}, observed));
}

void runTaggedHandoffs(Observations& observed)
{
    auto context =
        panda::Engine::create({.applicationName = "Panda tagged CUDA handoff",
                               .enableValidation = true,
                               .externalMemorySupport = panda::EngineOptions::ExternalMemorySupport::Required});
    if (!context && context.error().code == panda::ErrorCode::Unsupported)
    {
        GTEST_SKIP() << context.error().message;
    }
    ASSERT_TRUE(context) << context.error().message;
    if (!context->getFeatures().externalSemaphoreExportEnabled)
    {
        GTEST_SKIP() << "External timeline semaphore export is unavailable";
    }
    auto session = panda::cuda::Session::create(context->getDeviceInfo().deviceUuid);
    ASSERT_TRUE(session) << session.error().message;
    ASSERT_NO_FATAL_FAILURE(exerciseWithScratch(*context, *session, observed));
}
}

TEST(ExternalBufferHandoffSystem, VulkanReadsCudaResultsAfterTwoConsecutiveHandoffs)
{
    const auto availability = panda::cuda::queryAvailability();
    ASSERT_TRUE(availability);
    if (*availability != panda::cuda::Availability::Available)
    {
        GTEST_SKIP() << "CUDA runtime has no usable device";
    }
    auto observed = Observations {};
    auto records = panda::test::LogRecords {};
    auto capture = panda::test::ProcessSinkRegistration {records};
    ASSERT_NO_FATAL_FAILURE(runTaggedHandoffs(observed));
    if (testing::Test::IsSkipped())
    {
        return;
    }
    const auto expected = Observations {std::byte {0x78},
                                        std::byte {0x56},
                                        std::byte {0x34},
                                        std::byte {0x12},
                                        std::byte {0x21},
                                        std::byte {0x43},
                                        std::byte {0x65},
                                        std::byte {0x87}};
    EXPECT_EQ(observed, expected);
    EXPECT_FALSE(std::ranges::any_of(records.entries, [](const auto& entry) {
        return entry.level == panda::log::Level::Error;
    }));
}
