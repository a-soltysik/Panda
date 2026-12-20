#include <driver_types.h>
#include <gmock/gmock.h>
#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <expected>
#include <panda/DeviceUuid.hpp>
#include <panda/Engine.hpp>
#include <panda/EngineOptions.hpp>
#include <panda/Error.hpp>
#include <panda/cuda/Session.hpp>
#include <panda/cuda/SharedBuffer.hpp>
#include <panda/interop/ExternalBuffer.hpp>
#include <panda/interop/ExternalBufferManager.hpp>
#include <panda/resources/Buffer.hpp>
#include <span>
#include <string>
#include <utility>
#include <vector>

#ifdef __linux__
#    include <unistd.h>
#endif

#include "FakeHandle.hpp"
#include "ScopedMock.hpp"
#include "external/cuda/CudaRuntimeMock.hpp"

namespace
{
using panda::test::fakeHandle;

void expectCudaDeviceAndStream(panda::test::CudaRuntimeMock& cudaRuntime,
                               const panda::DeviceUuid& deviceUuid,
                               cudaStream_t stream,
                               int deviceSelectionCalls)
{
    auto properties = cudaDeviceProp {};
    std::memcpy(std::span {properties.uuid.bytes}.data(), deviceUuid.data(), deviceUuid.size());
    ON_CALL(cudaRuntime, cudaGetDeviceCount(testing::NotNull())).WillByDefault([](auto* count) {
        *count = 1;
        return cudaSuccess;
    });
    EXPECT_CALL(cudaRuntime, cudaGetDeviceCount(testing::NotNull())).Times(1);
    ON_CALL(cudaRuntime, cudaGetDeviceProperties(testing::NotNull(), 0))
        .WillByDefault([properties](auto* output, auto) {
            *output = properties;
            return cudaSuccess;
        });
    EXPECT_CALL(cudaRuntime, cudaGetDeviceProperties(testing::NotNull(), 0)).Times(1);
    EXPECT_CALL(cudaRuntime, cudaSetDevice(0)).Times(deviceSelectionCalls).WillRepeatedly(testing::Return(cudaSuccess));
    ON_CALL(cudaRuntime, cudaStreamCreateWithFlags(testing::NotNull(), cudaStreamNonBlocking))
        .WillByDefault([stream](auto* output, auto) {
            *output = stream;
            return cudaSuccess;
        });
    EXPECT_CALL(cudaRuntime, cudaStreamCreateWithFlags(testing::NotNull(), cudaStreamNonBlocking)).Times(1);
    ON_CALL(cudaRuntime, cudaStreamDestroy(stream)).WillByDefault(testing::Return(cudaSuccess));
    EXPECT_CALL(cudaRuntime, cudaStreamDestroy(stream)).Times(1);
}

auto createHandoffBuffers(const panda::interop::ExternalBufferManager& externalBuffers)
    -> panda::Result<std::array<panda::interop::ExternalBuffer, 3>>
{
    auto buffers = std::array<panda::interop::ExternalBuffer, 3> {};
    for (auto& buffer : buffers)
    {
        auto created =
            externalBuffers.createBuffer({.sizeBytes = 1024, .usage = ::panda::resources::BufferUsage::Storage});
        if (!created)
        {
            return std::unexpected {created.error()};
        }
        if (!created->hasSemaphore())
        {
            return std::unexpected {
                panda::makeError(panda::ErrorCode::Unsupported, "External timeline semaphore export is unavailable")};
        }
        buffer = std::move(*created);
    }
    return buffers;
}

auto importHandoffBuffers(panda::cuda::Session& session, std::array<panda::interop::ExternalBuffer, 3>& buffers)
    -> panda::Result<std::array<panda::cuda::SharedBuffer, 3>>
{
    auto imported = std::array<panda::cuda::SharedBuffer, 3> {};
    for (auto index = std::size_t {}; index < imported.size(); ++index)
    {
        auto result = session.importBuffer(std::move(buffers.at(index)));
        if (!result)
        {
            return std::unexpected {result.error()};
        }
        imported.at(index) = std::move(*result);
    }
    return imported;
}

auto releaseHandoffBuffers(panda::interop::ExternalBufferManager& externalBuffers,
                           const std::array<panda::cuda::SharedBuffer, 3>& buffers)
    -> panda::Result<std::array<panda::interop::ExternalBufferRelease, 3>>
{
    auto releases = std::array<panda::interop::ExternalBufferRelease, 3> {};
    for (auto index = std::size_t {}; index < releases.size(); ++index)
    {
        auto release = externalBuffers.releaseToExternal(buffers.at(index).getBuffer());
        if (!release)
        {
            return std::unexpected {release.error()};
        }
        EXPECT_EQ(release->getWaitValue().getValue(), 1U);
        EXPECT_EQ(release->getSignalValue().getValue(), 2U);
        releases.at(index) = std::move(*release);
    }
    return releases;
}

void expectHandoffCleanup(panda::test::CudaRuntimeMock& cudaRuntime,
                          cudaStream_t stream,
                          const std::array<cudaExternalSemaphore_t, 3>& semaphores,
                          const std::array<void*, 3>& devicePointers,
                          const std::array<cudaExternalMemory_t, 3>& memories)
{
    ON_CALL(cudaRuntime, cudaStreamSynchronize(stream)).WillByDefault(testing::Return(cudaSuccess));
    EXPECT_CALL(cudaRuntime, cudaStreamSynchronize(stream)).Times(3);
    for (auto* const semaphore : semaphores)
    {
        ON_CALL(cudaRuntime, cudaDestroyExternalSemaphore(semaphore)).WillByDefault(testing::Return(cudaSuccess));
        EXPECT_CALL(cudaRuntime, cudaDestroyExternalSemaphore(semaphore)).Times(1);
    }
    for (auto* const devicePointer : devicePointers)
    {
        ON_CALL(cudaRuntime, cudaFree(devicePointer)).WillByDefault(testing::Return(cudaSuccess));
        EXPECT_CALL(cudaRuntime, cudaFree(devicePointer)).Times(1);
    }
    for (auto* const memory : memories)
    {
        ON_CALL(cudaRuntime, cudaDestroyExternalMemory(memory)).WillByDefault(testing::Return(cudaSuccess));
        EXPECT_CALL(cudaRuntime, cudaDestroyExternalMemory(memory)).Times(1);
    }
}

void releaseImportedBuffers(std::array<panda::cuda::SharedBuffer, 3>& buffers)
{
    std::ranges::fill(buffers, panda::cuda::SharedBuffer {});
}
}

TEST(ExternalBufferCudaSystem, ReleasesImportedMemoryWhenSemaphoreImportFails)
{
    auto context =
        panda::Engine::create({.externalMemorySupport = panda::EngineOptions::ExternalMemorySupport::Required});
    if (!context && context.error().code == panda::ErrorCode::Unsupported)
    {
        GTEST_SKIP() << context.error().message;
    }
    ASSERT_TRUE(context) << context.error().message;

    auto buffer = context->getExternalBufferManager().createBuffer(
        {.sizeBytes = 1024, .usage = ::panda::resources::BufferUsage::Storage});
    if (!buffer && buffer.error().code == panda::ErrorCode::Unsupported)
    {
        GTEST_SKIP() << buffer.error().message;
    }
    ASSERT_TRUE(buffer) << buffer.error().message;
    if (!buffer->hasSemaphore())
    {
        GTEST_SKIP() << "The selected Vulkan device cannot export a timeline semaphore";
    }
    const auto bufferSize = buffer->getSizeBytes();

    auto cudaRuntime = panda::test::ScopedMock<panda::test::CudaRuntimeMock> {};
    const auto deviceUuid = context->getDeviceInfo().deviceUuid;
    auto* const stream = fakeHandle<cudaStream_t>(1);
    expectCudaDeviceAndStream(cudaRuntime, deviceUuid, stream, 6);
    auto* const memory = fakeHandle<cudaExternalMemory_t>(2);
    auto* const devicePointer = fakeHandle<void*>(3);
    const auto semaphoreHandleValue = buffer->getSemaphoreHandle().get();
#ifdef _WIN32
    constexpr auto memoryHandleType = cudaExternalMemoryHandleTypeOpaqueWin32;
    constexpr auto semaphoreHandleType = cudaExternalSemaphoreHandleTypeTimelineSemaphoreWin32;
#else
    constexpr auto memoryHandleType = cudaExternalMemoryHandleTypeOpaqueFd;
    constexpr auto semaphoreHandleType = cudaExternalSemaphoreHandleTypeTimelineSemaphoreFd;
#endif

    ON_CALL(cudaRuntime, cudaImportExternalMemory(testing::NotNull(), testing::NotNull()))
        .WillByDefault([&](auto* output, const auto* descriptor) {
            EXPECT_EQ(descriptor->type, memoryHandleType);
            EXPECT_EQ(descriptor->flags, cudaExternalMemoryDedicated);
#ifdef __linux__
            EXPECT_EQ(close(descriptor->handle.fd), 0);
#endif
            *output = memory;
            return cudaSuccess;
        });
    ON_CALL(cudaRuntime, cudaExternalMemoryGetMappedBuffer(testing::NotNull(), memory, testing::NotNull()))
        .WillByDefault([&](auto* output, auto, const auto* descriptor) {
            EXPECT_EQ(descriptor->size, bufferSize);
            *output = devicePointer;
            return cudaSuccess;
        });
    ON_CALL(cudaRuntime, cudaImportExternalSemaphore(testing::NotNull(), testing::NotNull()))
        .WillByDefault([&](auto*, const auto* descriptor) {
            EXPECT_EQ(descriptor->type, semaphoreHandleType);
#ifdef _WIN32
            using NativeWin32Handle = decltype(std::declval<cudaExternalSemaphoreHandleDesc>().handle.win32.handle);
            // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast, performance-no-int-to-ptr): CUDA expects a Win32 HANDLE.
            EXPECT_EQ(descriptor->handle.win32.handle, reinterpret_cast<NativeWin32Handle>(semaphoreHandleValue));
#else
            EXPECT_EQ(descriptor->handle.fd, static_cast<int>(semaphoreHandleValue));
#endif
            return cudaErrorNotSupported;
        });
    ON_CALL(cudaRuntime, cudaStreamSynchronize(stream)).WillByDefault(testing::Return(cudaSuccess));
    ON_CALL(cudaRuntime, cudaFree(devicePointer)).WillByDefault(testing::Return(cudaSuccess));
    ON_CALL(cudaRuntime, cudaDestroyExternalMemory(memory)).WillByDefault(testing::Return(cudaSuccess));
    {
        const auto orderedCalls = testing::InSequence {};
        EXPECT_CALL(cudaRuntime, cudaImportExternalMemory(testing::NotNull(), testing::NotNull())).Times(1);
        EXPECT_CALL(cudaRuntime, cudaExternalMemoryGetMappedBuffer(testing::NotNull(), memory, testing::NotNull()))
            .Times(1);
        EXPECT_CALL(cudaRuntime, cudaImportExternalSemaphore(testing::NotNull(), testing::NotNull())).Times(1);
        EXPECT_CALL(cudaRuntime, cudaStreamSynchronize(stream)).Times(1);
        EXPECT_CALL(cudaRuntime, cudaFree(devicePointer)).Times(1);
        EXPECT_CALL(cudaRuntime, cudaDestroyExternalMemory(memory)).Times(1);
    }
    auto session = panda::cuda::Session::create(context->getDeviceInfo().deviceUuid);
    ASSERT_TRUE(session) << session.error().message;
    const auto imported = session->importBuffer(std::move(*buffer));
    ASSERT_FALSE(imported);
    EXPECT_EQ(imported.error().code, panda::ErrorCode::Unsupported);
    ASSERT_TRUE(imported.error().native.has_value());
    EXPECT_EQ(imported.error().native->api, "CUDA");
    EXPECT_EQ(imported.error().native->code, cudaErrorNotSupported);
    EXPECT_TRUE(session->close());
}

TEST(ExternalBufferCudaSystem, RejectsDeviceUuidMismatchBeforeNativeImport)
{
    auto context =
        panda::Engine::create({.externalMemorySupport = panda::EngineOptions::ExternalMemorySupport::Required});
    if (!context && context.error().code == panda::ErrorCode::Unsupported)
    {
        GTEST_SKIP() << context.error().message;
    }
    ASSERT_TRUE(context) << context.error().message;

    auto buffer = context->getExternalBufferManager().createBuffer(
        {.sizeBytes = 1024, .usage = ::panda::resources::BufferUsage::Storage});
    if (!buffer && buffer.error().code == panda::ErrorCode::Unsupported)
    {
        GTEST_SKIP() << buffer.error().message;
    }
    ASSERT_TRUE(buffer) << buffer.error().message;

    auto cudaRuntime = panda::test::ScopedMock<panda::test::CudaRuntimeMock> {};
    auto mismatchedUuid = context->getDeviceInfo().deviceUuid;
    mismatchedUuid.front() ^= std::uint8_t {0xff};
    auto* const stream = fakeHandle<cudaStream_t>(4);
    expectCudaDeviceAndStream(cudaRuntime, mismatchedUuid, stream, 2);
    EXPECT_CALL(cudaRuntime, cudaImportExternalMemory(testing::_, testing::_)).Times(0);
    EXPECT_CALL(cudaRuntime, cudaImportExternalSemaphore(testing::_, testing::_)).Times(0);
    auto session = panda::cuda::Session::create(mismatchedUuid);
    ASSERT_TRUE(session) << session.error().message;
    const auto imported = session->importBuffer(std::move(*buffer));
    ASSERT_FALSE(imported);
    EXPECT_EQ(imported.error().code, panda::ErrorCode::InvalidArgument);
    EXPECT_TRUE(session->close());
}

TEST(ExternalBufferCudaSystem, QueuesWorkBetweenTimelineWaitAndSignal)
{
    auto context =
        panda::Engine::create({.externalMemorySupport = panda::EngineOptions::ExternalMemorySupport::Required});
    if (!context && context.error().code == panda::ErrorCode::Unsupported)
    {
        GTEST_SKIP() << context.error().message;
    }
    ASSERT_TRUE(context) << context.error().message;

    auto& externalBuffers = context->getExternalBufferManager();
    auto buffersResult = createHandoffBuffers(externalBuffers);
    if (!buffersResult && buffersResult.error().code == panda::ErrorCode::Unsupported)
    {
        GTEST_SKIP() << buffersResult.error().message;
    }
    ASSERT_TRUE(buffersResult) << buffersResult.error().message;
    auto buffers = std::move(*buffersResult);

    auto cudaRuntime = panda::test::ScopedMock<panda::test::CudaRuntimeMock> {};
    const auto deviceUuid = context->getDeviceInfo().deviceUuid;
    auto* const stream = fakeHandle<cudaStream_t>(5);
    expectCudaDeviceAndStream(cudaRuntime, deviceUuid, stream, 24);
    const auto memories = std::array {fakeHandle<cudaExternalMemory_t>(6),
                                      fakeHandle<cudaExternalMemory_t>(16),
                                      fakeHandle<cudaExternalMemory_t>(26)};
    const auto semaphores = std::array {fakeHandle<cudaExternalSemaphore_t>(7),
                                        fakeHandle<cudaExternalSemaphore_t>(17),
                                        fakeHandle<cudaExternalSemaphore_t>(27)};
    const auto devicePointers = std::array {fakeHandle<void*>(8), fakeHandle<void*>(18), fakeHandle<void*>(28)};
    auto importIndex = std::size_t {};
    auto mapIndex = std::size_t {};
    auto semaphoreIndex = std::size_t {};
    auto callOrder = std::vector<int> {};

    constexpr auto waitValues = std::array<std::uint64_t, 4> {1, 1, 1, 1};
    constexpr auto waitOrder = std::array {1, 2, 5, 8};
    constexpr auto waitResults = std::array {cudaErrorNotSupported, cudaSuccess, cudaSuccess, cudaSuccess};
    auto waitIndex = std::size_t {};
    constexpr auto signalValues = std::array<std::uint64_t, 3> {2, 2, 2};
    constexpr auto signalOrder = std::array {4, 7, 10};
    constexpr auto signalResults = std::array {cudaSuccess, cudaSuccess, cudaErrorNotSupported};
    auto signalIndex = std::size_t {};
    ON_CALL(cudaRuntime, cudaImportExternalMemory(testing::NotNull(), testing::NotNull()))
        .WillByDefault([&](auto* output, [[maybe_unused]] const auto* descriptor) {
            auto* const imported = memories.at(importIndex++);
#ifdef __linux__
            EXPECT_EQ(close(descriptor->handle.fd), 0);
#endif
            *output = imported;
            return cudaSuccess;
        });
    EXPECT_CALL(cudaRuntime, cudaImportExternalMemory(testing::NotNull(), testing::NotNull())).Times(3);
    ON_CALL(cudaRuntime, cudaExternalMemoryGetMappedBuffer(testing::NotNull(), testing::_, testing::NotNull()))
        .WillByDefault([&](auto* output, auto, const auto*) {
            *output = devicePointers.at(mapIndex++);
            return cudaSuccess;
        });
    EXPECT_CALL(cudaRuntime, cudaExternalMemoryGetMappedBuffer(testing::NotNull(), testing::_, testing::NotNull()))
        .Times(3);
    ON_CALL(cudaRuntime, cudaImportExternalSemaphore(testing::NotNull(), testing::NotNull()))
        .WillByDefault([&](auto* output, [[maybe_unused]] const auto* descriptor) {
            auto* const imported = semaphores.at(semaphoreIndex++);
#ifdef __linux__
            EXPECT_EQ(close(descriptor->handle.fd), 0);
#endif
            *output = imported;
            return cudaSuccess;
        });
    EXPECT_CALL(cudaRuntime, cudaImportExternalSemaphore(testing::NotNull(), testing::NotNull())).Times(3);
    ON_CALL(cudaRuntime, cudaWaitExternalSemaphoresAsync(testing::NotNull(), testing::NotNull(), 1, stream))
        .WillByDefault([&](const auto*, const auto* params, auto, auto) {
            EXPECT_EQ(params->params.fence.value, waitValues.at(waitIndex));
            callOrder.push_back(waitOrder.at(waitIndex));
            return waitResults.at(waitIndex++);
        });
    EXPECT_CALL(cudaRuntime, cudaWaitExternalSemaphoresAsync(testing::NotNull(), testing::NotNull(), 1, stream))
        .Times(4);
    ON_CALL(cudaRuntime, cudaSignalExternalSemaphoresAsync(testing::NotNull(), testing::NotNull(), 1, stream))
        .WillByDefault([&](const auto*, const auto* params, auto, auto) {
            EXPECT_EQ(params->params.fence.value, signalValues.at(signalIndex));
            callOrder.push_back(signalOrder.at(signalIndex));
            return signalResults.at(signalIndex++);
        });
    EXPECT_CALL(cudaRuntime, cudaSignalExternalSemaphoresAsync(testing::NotNull(), testing::NotNull(), 1, stream))
        .Times(3);
    expectHandoffCleanup(cudaRuntime, stream, semaphores, devicePointers, memories);

    auto session = panda::cuda::Session::create(context->getDeviceInfo().deviceUuid);
    ASSERT_TRUE(session) << session.error().message;
    auto importedResult = importHandoffBuffers(*session, buffers);
    ASSERT_TRUE(importedResult) << importedResult.error().message;
    auto imported = std::move(*importedResult);
    auto releasesResult = releaseHandoffBuffers(externalBuffers, imported);
    ASSERT_TRUE(releasesResult) << releasesResult.error().message;
    auto releases = std::move(*releasesResult);
    auto invalidRelease = panda::interop::ExternalBufferRelease {};
    auto invalid = imported.at(0).submitWork(invalidRelease, {});
    ASSERT_FALSE(invalid);
    EXPECT_EQ(invalid.error().code, panda::ErrorCode::InvalidArgument);

    auto callbackCalled = false;
    const auto wrongBuffer = imported.at(0).submitWork(releases.at(1), [&](auto, auto, auto) -> panda::Result<void> {
        callbackCalled = true;
        return {};
    });
    ASSERT_FALSE(wrongBuffer);
    EXPECT_EQ(wrongBuffer.error().code, panda::ErrorCode::InvalidArgument);
    EXPECT_FALSE(callbackCalled);

    const auto noCallback = imported.at(0).submitWork(releases.at(0), {});
    ASSERT_FALSE(noCallback);
    EXPECT_EQ(noCallback.error().code, panda::ErrorCode::InvalidArgument);
    EXPECT_FALSE(callbackCalled);

    const auto failedWait = imported.at(0).submitWork(releases.at(0), [&](auto, auto, auto) -> panda::Result<void> {
        callbackCalled = true;
        return {};
    });
    ASSERT_FALSE(failedWait);
    EXPECT_EQ(failedWait.error().code, panda::ErrorCode::Unsupported);
    EXPECT_FALSE(callbackCalled);

    const auto submitted =
        imported.at(0).submitWork(releases.at(0), [&](auto callbackStream, auto* callbackBuffer, auto size) {
            EXPECT_EQ(callbackStream, stream);
            EXPECT_EQ(callbackBuffer, devicePointers.at(0));
            EXPECT_EQ(size, 1024U);
            callOrder.push_back(3);
            return panda::Result<void> {};
        });
    ASSERT_TRUE(submitted) << submitted.error().message;
    EXPECT_TRUE(submitted->workResult);
    const auto reusedRelease = imported.at(0).submitWork(releases.at(0), [](auto, auto*, auto) {
        return panda::Result<void> {};
    });
    ASSERT_FALSE(reusedRelease);
    EXPECT_EQ(reusedRelease.error().code, panda::ErrorCode::InvalidArgument);

    const auto failedWork = imported.at(1).submitWork(releases.at(1), [&](auto, auto*, auto) -> panda::Result<void> {
        callOrder.push_back(6);
        return std::unexpected {panda::makeError(panda::ErrorCode::BackendFailure, "injected callback failure")};
    });
    ASSERT_TRUE(failedWork) << failedWork.error().message;
    ASSERT_FALSE(failedWork->workResult);
    EXPECT_EQ(failedWork->workResult.error().code, panda::ErrorCode::BackendFailure);

    auto callbackRanBeforeSignalFailure = false;
    const auto failedSignal = imported.at(2).submitWork(releases.at(2), [&](auto, auto*, auto) {
        callbackRanBeforeSignalFailure = true;
        callOrder.push_back(9);
        return panda::Result<void> {};
    });
    ASSERT_FALSE(failedSignal);
    EXPECT_EQ(failedSignal.error().code, panda::ErrorCode::Unsupported);
    EXPECT_TRUE(callbackRanBeforeSignalFailure);
    auto callbackRanAfterSignalFailure = false;
    const auto faultedHandoff = imported.at(2).submitWork(releases.at(2), [&](auto, auto*, auto) {
        callbackRanAfterSignalFailure = true;
        return panda::Result<void> {};
    });
    ASSERT_FALSE(faultedHandoff);
    EXPECT_EQ(faultedHandoff.error().code, panda::ErrorCode::BackendFailure);
    EXPECT_FALSE(callbackRanAfterSignalFailure);
    const auto blockedAcquire = externalBuffers.acquireFromExternal(releases.at(2));
    ASSERT_FALSE(blockedAcquire);
    EXPECT_EQ(blockedAcquire.error().code, panda::ErrorCode::BackendFailure);
    EXPECT_EQ(callOrder, (std::vector<int> {1, 2, 3, 4, 5, 6, 7, 8, 9, 10}));

    releaseImportedBuffers(imported);
    EXPECT_TRUE(session->close());
}
