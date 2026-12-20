#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <panda/Engine.hpp>
#include <panda/EngineOptions.hpp>
#include <panda/Error.hpp>
#include <panda/interop/ExternalBuffer.hpp>
#include <panda/interop/ExternalSemaphoreHandle.hpp>
#include <panda/resources/Buffer.hpp>

TEST(ExternalBufferSystem, DefaultConstructsAnEmptyOwner)
{
    const auto empty = panda::interop::ExternalBuffer {};
    EXPECT_FALSE(empty.isValid());
    EXPECT_FALSE(empty.hasSemaphore());
}

TEST(ExternalBufferSystem, CreatesDedicatedBufferAndOwnsPlatformHandle)
{
    auto context =
        panda::Engine::create({.applicationName = "Panda external buffer smoke",
                               .externalMemorySupport = panda::EngineOptions::ExternalMemorySupport::Required});
    if (!context && context.error().code == panda::ErrorCode::Unsupported)
    {
        GTEST_SKIP() << context.error().message;
    }
    ASSERT_TRUE(context) << context.error().message;

    auto created = context->getExternalBufferManager().createBuffer(
        {.sizeBytes = 1024, .usage = ::panda::resources::BufferUsage::Storage});
    if (!created && created.error().code == panda::ErrorCode::Unsupported)
    {
        GTEST_SKIP() << created.error().message;
    }
    ASSERT_TRUE(created) << created.error().message;
    EXPECT_TRUE(created->isValid());
    EXPECT_TRUE(created->getBuffer().isValid());
    EXPECT_EQ(created->getSizeBytes(), 1024);
    EXPECT_GE(created->getAllocationSize(), created->getSizeBytes());
    EXPECT_TRUE(created->getMemoryHandle().isValid());
    EXPECT_EQ(created->hasSemaphore(), context->getFeatures().externalSemaphoreExportEnabled);
    EXPECT_EQ(created->getSemaphoreHandle().isValid(), created->hasSemaphore());
#ifdef _WIN32
    if (created->hasSemaphore())
    {
        EXPECT_EQ(created->getSemaphoreHandle().getType(), panda::interop::ExternalSemaphoreHandleType::OpaqueWin32);
    }
#elifdef __linux__
    if (created->hasSemaphore())
    {
        EXPECT_EQ(created->getSemaphoreHandle().getType(), panda::interop::ExternalSemaphoreHandleType::OpaqueFd);
    }
#endif
    auto memoryHandle = created->takeMemoryHandle();
    EXPECT_TRUE(memoryHandle.isValid());
    EXPECT_FALSE(created->getMemoryHandle().isValid());
    EXPECT_TRUE(created->isValid());
    if (created->hasSemaphore())
    {
        auto semaphoreHandle = created->takeSemaphoreHandle();
        EXPECT_TRUE(semaphoreHandle.isValid());
        EXPECT_FALSE(created->getSemaphoreHandle().isValid());
        EXPECT_TRUE(created->hasSemaphore());
    }
}

TEST(ExternalBufferSystem, RejectsOrdinaryAndForeignEngineBuffers)
{
    const auto options =
        panda::EngineOptions {.externalMemorySupport = panda::EngineOptions::ExternalMemorySupport::Required};
    auto owner = panda::Engine::create(options);
    if (!owner && owner.error().code == panda::ErrorCode::Unsupported)
    {
        GTEST_SKIP() << owner.error().message;
    }
    ASSERT_TRUE(owner) << owner.error().message;
    auto foreignOwner = panda::Engine::create(options);
    if (!foreignOwner && foreignOwner.error().code == panda::ErrorCode::Unsupported)
    {
        GTEST_SKIP() << foreignOwner.error().message;
    }
    ASSERT_TRUE(foreignOwner) << foreignOwner.error().message;
    if (owner->getDeviceInfo().deviceUuid != foreignOwner->getDeviceInfo().deviceUuid)
    {
        GTEST_SKIP() << "Both Engines must select the same Vulkan device";
    }
    if (!owner->getFeatures().externalSemaphoreExportEnabled)
    {
        GTEST_SKIP() << "External semaphore export is unavailable on the selected device";
    }

    auto ordinary =
        owner->getResourceManager().createBuffer({.sizeBytes = 64, .usage = ::panda::resources::BufferUsage::Storage});
    ASSERT_TRUE(ordinary) << ordinary.error().message;
    const auto ordinaryRelease = owner->getExternalBufferManager().releaseToExternal(*ordinary);
    ASSERT_FALSE(ordinaryRelease);
    EXPECT_EQ(ordinaryRelease.error().code, panda::ErrorCode::InvalidArgument);

    auto external = foreignOwner->getExternalBufferManager().createBuffer(
        {.sizeBytes = 64, .usage = ::panda::resources::BufferUsage::Storage});
    if (!external && external.error().code == panda::ErrorCode::Unsupported)
    {
        GTEST_SKIP() << external.error().message;
    }
    ASSERT_TRUE(external) << external.error().message;
    const auto foreignRelease = owner->getExternalBufferManager().releaseToExternal(external->getBuffer());
    ASSERT_FALSE(foreignRelease);
    EXPECT_EQ(foreignRelease.error().code, panda::ErrorCode::InvalidArgument);
    if (external->hasSemaphore())
    {
        auto release = foreignOwner->getExternalBufferManager().releaseToExternal(external->getBuffer());
        ASSERT_TRUE(release) << release.error().message;
        const auto foreignAcquire = owner->getExternalBufferManager().acquireFromExternal(*release);
        ASSERT_FALSE(foreignAcquire);
        EXPECT_EQ(foreignAcquire.error().code, panda::ErrorCode::InvalidArgument);
        EXPECT_EQ(release->getWaitValue().getValue(), 1U);
    }
}

TEST(ExternalBufferSystem, ReleaseSignalsTimelineAndPreventsVulkanUploadsUntilAcquire)
{
    auto context =
        panda::Engine::create({.applicationName = "Panda external handoff smoke",
                               .externalMemorySupport = panda::EngineOptions::ExternalMemorySupport::Required});
    if (!context && context.error().code == panda::ErrorCode::Unsupported)
    {
        GTEST_SKIP() << context.error().message;
    }
    ASSERT_TRUE(context) << context.error().message;
    if (!context->getFeatures().externalSemaphoreExportEnabled)
    {
        GTEST_SKIP() << "Selected Vulkan device cannot export a timeline semaphore";
    }

    auto& externalBuffers = context->getExternalBufferManager();
    auto buffer = externalBuffers.createBuffer(
        {.sizeBytes = 1024,
         .usage = ::panda::resources::BufferUsage::Storage | ::panda::resources::BufferUsage::TransferDestination});
    if (!buffer && buffer.error().code == panda::ErrorCode::Unsupported)
    {
        GTEST_SKIP() << buffer.error().message;
    }
    ASSERT_TRUE(buffer) << buffer.error().message;

    {
        auto batch = context->getSubmissionManager().createUploadBatch();
        const auto blocked = externalBuffers.releaseToExternal(buffer->getBuffer());
        ASSERT_FALSE(blocked);
        EXPECT_EQ(blocked.error().code, panda::ErrorCode::ResourcesInUse);
    }

    const auto externalView = buffer->getBuffer();
    auto released = externalBuffers.releaseToExternal(externalView);
    ASSERT_TRUE(released) << released.error().message;
    EXPECT_EQ(released->getWaitValue().getValue(), 1U);
    EXPECT_EQ(released->getSignalValue().getValue(), 2U);
    const auto duplicateRelease = externalBuffers.releaseToExternal(externalView);
    ASSERT_FALSE(duplicateRelease);
    EXPECT_EQ(duplicateRelease.error().code, panda::ErrorCode::InvalidArgument);
    auto batch = context->getSubmissionManager().createUploadBatch();
    const auto bytes = std::array<std::byte, 4> {};
    const auto blockedUpload = batch.write(externalView, 0, bytes);
    ASSERT_FALSE(blockedUpload);
    EXPECT_EQ(blockedUpload.error().code, panda::ErrorCode::ResourcesInUse);
}
