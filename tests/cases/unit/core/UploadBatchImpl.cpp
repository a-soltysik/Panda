// clang-format off
#include "VulkanHpp.hpp" // IWYU pragma: keep
#include <vulkan/vulkan.hpp>
// clang-format on

#include "upload/UploadBatchImpl.hpp"

#include <gmock/gmock.h>
#include <gtest/gtest.h>
#include <vulkan/vulkan_core.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <memory>
#include <panda/Error.hpp>
#include <panda/resources/Buffer.hpp>
#include <panda/resources/Mesh.hpp>
#include <panda/resources/PixelFormat.hpp>
#include <panda/resources/Texture.hpp>
#include <panda/submission/CompletionPoint.hpp>
#include <panda/submission/UploadBatch.hpp>
#include <span>
#include <utility>
#include <vector>

#include "ScopedMock.hpp"
#include "SubmissionQueue.hpp"
#include "VulkanTestSupport.hpp"
#include "panda/core/BufferResourceMock.hpp"
#include "panda/core/MemoryPoolMock.hpp"
#include "panda/core/MeshLayoutMock.hpp"
#include "panda/core/MeshResourceMock.hpp"
#include "panda/core/SubmissionQueueMock.hpp"
#include "panda/core/TextureResourceMock.hpp"
#include "panda/core/UploadManagerMock.hpp"
#include "resources/BufferResource.hpp"
#include "resources/MeshLayout.hpp"
#include "resources/MeshResource.hpp"
#include "resources/TextureResource.hpp"
#include "resources/memory/MemoryPool.hpp"
#include "upload/UploadBatchId.hpp"
#include "upload/UploadManager.hpp"
#include "upload/UploadOperation.hpp"

namespace
{
using panda::core::vulkan::resources::MemoryPool;
using panda::core::vulkan::resources::MeshLayout;
using panda::core::vulkan::upload::BufferUpload;
using panda::core::vulkan::upload::TextureUpload;
using panda::core::vulkan::upload::UploadBatchId;
using panda::core::vulkan::upload::UploadManager;
using panda::core::vulkan::upload::UploadOperation;
using panda::detail::BufferResource;
using panda::detail::MeshResource;
using panda::detail::TextureResource;
using panda::detail::UploadBatchImpl;
using testing::_;
using testing::NotNull;
using testing::Ref;
using testing::Return;
using testing::ReturnRef;

auto bufferDescription(std::uint64_t size) -> panda::resources::BufferDesc
{
    return {.sizeBytes = size, .usage = ::panda::resources::BufferUsage::TransferDestination};
}

auto textureDescription() -> panda::resources::TextureDesc
{
    return {
        .extent = glm::uvec2 {16, 16},
        .format = ::panda::resources::PixelFormat::Rgba8Unorm,
        .usage = ::panda::resources::TextureUsage::TransferDestination | ::panda::resources::TextureUsage::Sampled
    };
}

class UploadBatchImplTest : public panda::test::VulkanTestFixture
{
protected:
    void SetUp() override
    {
        EXPECT_CALL(submission, construct(Ref(device), 0));
        submissions = std::make_unique<panda::detail::SubmissionQueue>(device, 0);

        EXPECT_CALL(vulkan, vkGetPhysicalDeviceMemoryProperties(_, NotNull()))
            .WillOnce([](VkPhysicalDevice, VkPhysicalDeviceMemoryProperties* properties) {
                ASSERT_NE(properties, nullptr);
                properties->memoryTypeCount = 1;
                properties->memoryTypes[0] = {
                    .propertyFlags = static_cast<VkMemoryPropertyFlags>(vk::MemoryPropertyFlagBits::eDeviceLocal),
                    .heapIndex = 0};
                properties->memoryHeapCount = 1;
                properties->memoryHeaps[0] = {.size = 4096, .flags = 0};
            });
        EXPECT_CALL(vulkan, vkGetPhysicalDeviceProperties2(_, NotNull()))
            .WillOnce([](VkPhysicalDevice, VkPhysicalDeviceProperties2* properties) {
                ASSERT_NE(properties, nullptr);
                ASSERT_EQ(properties->sType, VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2);
                ASSERT_NE(properties->pNext, nullptr);
                const auto* header = static_cast<const VkBaseOutStructure*>(properties->pNext);
                ASSERT_EQ(header->sType, VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_MAINTENANCE_3_PROPERTIES);
                properties->properties.limits.maxMemoryAllocationCount = 8;
                auto* maintenance = static_cast<VkPhysicalDeviceMaintenance3Properties*>(properties->pNext);
                ASSERT_NE(maintenance, nullptr);
                maintenance->maxMemoryAllocationSize = 4096;
            });
        EXPECT_CALL(poolMock, destroy(_));
        pool = MemoryPool::create(physical, device);
        EXPECT_CALL(managerMock, destroy(_));
        manager = std::make_unique<UploadManager>(device, *pool, *submissions, 0);

        ON_CALL(buffers, getSize(_)).WillByDefault(Return(4096));
    }

    auto makeBatch() -> std::unique_ptr<UploadBatchImpl>
    {
        EXPECT_CALL(managerMock, retainBatch(Ref(*manager)));
        EXPECT_CALL(managerMock, releaseBatch(Ref(*manager)));
        return std::make_unique<UploadBatchImpl>(*manager, UploadBatchId {17});
    }

    auto makeBuffer(std::uint64_t size) -> std::shared_ptr<BufferResource>
    {
        const auto description = bufferDescription(size);
        // GMock's WillOnce wrapper triggers a false-positive leak report in clang-analyzer.
        EXPECT_CALL(buffers,
                    create(Ref(device), Ref(*pool), testing::Field(&panda::resources::BufferDesc::sizeBytes, size)))
            .Times(1)
            .WillRepeatedly(Return(panda::Result<void> {}));
        auto created = BufferResource::create(device, *pool, description);
        EXPECT_TRUE(created);
        return created ? std::move(*created) : nullptr;
    }

    auto makeTexture(const panda::resources::TextureDesc& description = textureDescription())
        -> std::shared_ptr<TextureResource>
    {
        // GMock's WillOnce wrapper triggers a false-positive leak report in clang-analyzer.
        EXPECT_CALL(textures, create(Ref(device), Ref(*pool), _))
            .Times(1)
            .WillRepeatedly(Return(panda::Result<void> {}));
        auto created = TextureResource::create(device, *pool, description);
        EXPECT_TRUE(created);
        return created ? std::move(*created) : nullptr;
    }

    auto makeMesh() -> std::shared_ptr<MeshResource>
    {
        const auto description = panda::resources::MeshDesc {
            .vertexCount = 3,
            .vertexStrideBytes = 4,
            .indices = panda::resources::MeshIndexDesc {.count = 3, .type = panda::resources::MeshIndexType::UInt16},
            .attributes = {}
        };
        meshVertexBuffer = makeBuffer(12);
        meshIndexBuffer = makeBuffer(6);
        EXPECT_CALL(layouts, create(_))
            .WillOnce(Return(panda::test::MeshLayoutPlan {.vertexSize = 12, .indexSize = 6}));
        auto layout = MeshLayout::create(description);
        EXPECT_TRUE(layout);
        if (!layout)
        {
            return nullptr;
        }
        meshLayout = std::make_unique<MeshLayout>(*layout);
        EXPECT_CALL(meshes, create(Ref(device), Ref(*pool), _))
            .WillOnce(Return(panda::Result<panda::test::MeshResourcePlan> {
                panda::test::MeshResourcePlan {.vertexBuffer = meshVertexBuffer,
                                               .indexBuffer = meshIndexBuffer,
                                               .layout = meshLayout.get()}
        }));
        ON_CALL(meshes, getVertexBuffer(_)).WillByDefault(ReturnRef(meshVertexBuffer));
        ON_CALL(meshes, getIndexBuffer(_)).WillByDefault(ReturnRef(meshIndexBuffer));
        ON_CALL(meshes, getLayout(_)).WillByDefault(ReturnRef(*meshLayout));
        auto created = MeshResource::create(device, *pool, description);
        EXPECT_TRUE(created);
        return created ? std::move(*created) : nullptr;
    }

    panda::test::ScopedMock<panda::test::MemoryPoolMock> poolMock;
    panda::test::ScopedMock<panda::test::SubmissionQueueMock> submission;
    panda::test::ScopedMock<panda::test::UploadManagerMock> managerMock;
    panda::test::ScopedMock<panda::test::BufferResourceMock> buffers;
    panda::test::ScopedMock<panda::test::TextureResourceMock> textures;
    panda::test::ScopedMock<panda::test::MeshResourceMock> meshes;
    panda::test::ScopedMock<panda::test::MeshLayoutMock> layouts;
    std::unique_ptr<MemoryPool> pool;
    std::unique_ptr<panda::detail::SubmissionQueue> submissions;
    std::unique_ptr<UploadManager> manager;
    std::unique_ptr<MeshLayout> meshLayout;
    std::shared_ptr<BufferResource> meshVertexBuffer;
    std::shared_ptr<BufferResource> meshIndexBuffer;
};
}

TEST_F(UploadBatchImplTest, ReturnsBufferValidationFailureWithoutCollectingOrAllocating)
{
    auto destination = makeBuffer(64);
    auto batch = makeBatch();
    const auto payload = std::array {std::byte {1}, std::byte {2}};
    const auto failure = panda::Result<void> {
        std::unexpected {panda::makeError(panda::ErrorCode::InvalidArgument, "Controlled validation failure")}};
    EXPECT_CALL(managerMock, validateWrite(Ref(*manager), destination, 8, payload.size())).WillOnce(Return(failure));

    const auto result = batch->write(destination, 8, payload);

    ASSERT_FALSE(result);
    EXPECT_EQ(result.error().code, panda::ErrorCode::InvalidArgument);
}

TEST_F(UploadBatchImplTest, ReturnsCollectionFailureBeforeCreatingAStagingPage)
{
    auto destination = makeBuffer(64);
    auto batch = makeBatch();
    const auto payload = std::array {std::byte {1}, std::byte {2}};
    EXPECT_CALL(managerMock, validateWrite(Ref(*manager), destination, 8, payload.size()))
        .WillOnce(Return(panda::Result<void> {}));
    EXPECT_CALL(managerMock, collect(Ref(*manager)))
        .WillOnce(Return(panda::Result<void> {
            std::unexpected {panda::makeError(panda::ErrorCode::DeviceLost, "Controlled collection failure")}}));

    const auto result = batch->write(destination, 8, payload);

    ASSERT_FALSE(result);
    EXPECT_EQ(result.error().code, panda::ErrorCode::DeviceLost);
}

TEST_F(UploadBatchImplTest, ReusesStagingAndKeepsOrderedBufferWritesForRetry)
{
    auto destination = makeBuffer(64);
    auto page = makeBuffer(4096);
    auto batch = makeBatch();
    const auto first = std::array {std::byte {1}, std::byte {2}, std::byte {3}};
    const auto second = std::array {std::byte {4}, std::byte {5}};

    EXPECT_CALL(managerMock, validateWrite(Ref(*manager), destination, 12, first.size()))
        .WillOnce(Return(panda::Result<void> {}));
    EXPECT_CALL(managerMock, validateWrite(Ref(*manager), destination, 24, second.size()))
        .WillOnce(Return(panda::Result<void> {}));
    EXPECT_CALL(managerMock, collect(Ref(*manager))).Times(2).WillRepeatedly(Return(panda::Result<void> {}));
    EXPECT_CALL(managerMock, createStaging(Ref(*manager), 4096)).WillOnce(Return(page));
    EXPECT_CALL(buffers, writeMapped(Ref(*page), 0, _))
        .WillOnce([&](const BufferResource&, std::uint64_t, std::span<const std::byte> bytes) {
            EXPECT_THAT(bytes, testing::ElementsAreArray(first));
            return panda::Result<void> {};
        });
    EXPECT_CALL(buffers, writeMapped(Ref(*page), 3, _))
        .WillOnce([&](const BufferResource&, std::uint64_t, std::span<const std::byte> bytes) {
            EXPECT_THAT(bytes, testing::ElementsAreArray(second));
            return panda::Result<void> {};
        });
    EXPECT_CALL(buffers, getSize(Ref(*page))).WillOnce(Return(4096));
    ASSERT_TRUE(batch->write(destination, 12, first));
    ASSERT_TRUE(batch->write(destination, 24, second));

    const auto failure = panda::Result<panda::submission::CompletionPoint> {
        std::unexpected {panda::makeError(panda::ErrorCode::ResourceExhausted, "Controlled submit failure")}};
    EXPECT_CALL(managerMock, submit(Ref(*manager), _, _))
        .WillOnce([&](UploadManager&,
                      std::span<const UploadOperation> writes,
                      std::span<const std::shared_ptr<BufferResource>> pages) {
            EXPECT_EQ(writes.size(), 2);
            EXPECT_EQ(pages.size(), 1);
            if (writes.size() != 2 || pages.size() != 1)
            {
                return failure;
            }
            const auto& firstWrite = std::get<BufferUpload>(writes[0]);
            const auto& secondWrite = std::get<BufferUpload>(writes[1]);
            EXPECT_EQ(firstWrite.staging, page);
            EXPECT_EQ(firstWrite.stagingOffset, 0);
            EXPECT_EQ(firstWrite.destination, destination);
            EXPECT_EQ(firstWrite.offset, 12);
            EXPECT_EQ(firstWrite.size, first.size());
            EXPECT_EQ(secondWrite.staging, page);
            EXPECT_EQ(secondWrite.stagingOffset, 3);
            EXPECT_EQ(secondWrite.destination, destination);
            EXPECT_EQ(secondWrite.offset, 24);
            EXPECT_EQ(secondWrite.size, second.size());
            return failure;
        })
        .WillOnce([&](UploadManager&,
                      std::span<const UploadOperation> writes,
                      std::span<const std::shared_ptr<BufferResource>> pages) {
            EXPECT_EQ(writes.size(), 2);
            EXPECT_EQ(pages.size(), 1);
            return panda::Result<panda::submission::CompletionPoint> {panda::submission::CompletionPoint {}};
        });

    const auto failed = batch->submit();
    ASSERT_FALSE(failed);
    EXPECT_EQ(failed.error().code, panda::ErrorCode::ResourceExhausted);

    const auto retried = batch->submit();
    EXPECT_TRUE(retried);
}

TEST_F(UploadBatchImplTest, StagesVertexAndIndexWritesAsOneOrderedMeshOperation)
{
    auto mesh = makeMesh();
    ASSERT_TRUE(mesh);
    ASSERT_NE(meshLayout, nullptr);
    auto page = makeBuffer(4096);
    auto batch = makeBatch();
    const auto vertices = std::array {std::byte {1},
                                      std::byte {2},
                                      std::byte {3},
                                      std::byte {4},
                                      std::byte {5},
                                      std::byte {6},
                                      std::byte {7},
                                      std::byte {8},
                                      std::byte {9},
                                      std::byte {10},
                                      std::byte {11},
                                      std::byte {12}};
    const auto indices =
        std::array {std::byte {13}, std::byte {14}, std::byte {15}, std::byte {16}, std::byte {17}, std::byte {18}};
    EXPECT_CALL(layouts, getVertexSize(_)).WillOnce(Return(12));
    EXPECT_CALL(layouts, getIndexSize(_)).WillOnce(Return(6));
    EXPECT_CALL(meshes, getVertexBuffer(_)).Times(2).WillRepeatedly(ReturnRef(meshVertexBuffer));
    EXPECT_CALL(meshes, getIndexBuffer(_)).Times(3).WillRepeatedly(ReturnRef(meshIndexBuffer));
    EXPECT_CALL(meshes, getLayout(_)).WillOnce(ReturnRef(*meshLayout));
    EXPECT_CALL(managerMock, validateWrite(Ref(*manager), meshVertexBuffer, 0, vertices.size()))
        .WillOnce(Return(panda::Result<void> {}));
    EXPECT_CALL(managerMock, validateWrite(Ref(*manager), meshIndexBuffer, 0, indices.size()))
        .WillOnce(Return(panda::Result<void> {}));
    EXPECT_CALL(managerMock, collect(Ref(*manager))).Times(2).WillRepeatedly(Return(panda::Result<void> {}));
    EXPECT_CALL(managerMock, createStaging(Ref(*manager), 4096)).WillOnce(Return(page));
    EXPECT_CALL(buffers, writeMapped(Ref(*page), 0, _)).WillOnce(Return(panda::Result<void> {}));
    EXPECT_CALL(buffers, writeMapped(Ref(*page), vertices.size(), _)).WillOnce(Return(panda::Result<void> {}));
    EXPECT_CALL(buffers, getSize(Ref(*page))).WillOnce(Return(4096));

    ASSERT_TRUE(batch->write(mesh, vertices, indices));
    EXPECT_CALL(managerMock, submit(Ref(*manager), _, _))
        .WillOnce([&](UploadManager&,
                      std::span<const UploadOperation> writes,
                      std::span<const std::shared_ptr<BufferResource>> pages) {
            EXPECT_EQ(writes.size(), 2);
            EXPECT_EQ(pages.size(), 1);
            if (writes.size() != 2 || pages.size() != 1)
            {
                return panda::Result<panda::submission::CompletionPoint> {panda::submission::CompletionPoint {}};
            }
            const auto& vertexWrite = std::get<BufferUpload>(writes[0]);
            const auto& indexWrite = std::get<BufferUpload>(writes[1]);
            EXPECT_EQ(vertexWrite.destination, meshVertexBuffer);
            EXPECT_EQ(vertexWrite.stagingOffset, 0);
            EXPECT_EQ(vertexWrite.size, vertices.size());
            EXPECT_EQ(indexWrite.destination, meshIndexBuffer);
            EXPECT_EQ(indexWrite.stagingOffset, vertices.size());
            EXPECT_EQ(indexWrite.size, indices.size());
            EXPECT_EQ(vertexWrite.staging, page);
            EXPECT_EQ(indexWrite.staging, page);
            return panda::Result<panda::submission::CompletionPoint> {panda::submission::CompletionPoint {}};
        });

    EXPECT_TRUE(batch->submit());
}

TEST_F(UploadBatchImplTest, AlignsTextureRegionsAndCommitsOneReservationAfterSubmit)
{
    auto texture = makeTexture();
    auto page = makeBuffer(4096);
    auto batch = makeBatch();
    const auto firstBytes = std::array {std::byte {1}, std::byte {2}, std::byte {3}};
    const auto secondBytes = std::array {std::byte {4}, std::byte {5}};
    const auto firstRegion = panda::submission::TextureUploadRegion {
        .offsetTexels = {0, 0},
        .extent = {1, 1}
    };
    const auto secondRegion = panda::submission::TextureUploadRegion {
        .offsetTexels = {1, 0},
        .extent = {1, 1}
    };
    const auto layout = panda::core::vulkan::upload::TextureUploadLayout {.rowLength = 4, .bufferOffsetAlignment = 4};

    EXPECT_CALL(managerMock, validateTextureWrite(Ref(*manager), texture, _, firstBytes.size()))
        .WillOnce(Return(layout));
    EXPECT_CALL(managerMock, validateTextureWrite(Ref(*manager), texture, _, secondBytes.size()))
        .WillOnce(Return(layout));
    EXPECT_CALL(textures, reserveUpload(Ref(*texture), _)).WillOnce(Return(panda::Result<void> {}));
    EXPECT_CALL(managerMock, collect(Ref(*manager))).Times(2).WillRepeatedly(Return(panda::Result<void> {}));
    EXPECT_CALL(managerMock, createStaging(Ref(*manager), 4096)).WillOnce(Return(page));
    EXPECT_CALL(buffers, writeMapped(Ref(*page), 0, _)).WillOnce(Return(panda::Result<void> {}));
    EXPECT_CALL(buffers, writeMapped(Ref(*page), 4, _)).WillOnce(Return(panda::Result<void> {}));
    EXPECT_CALL(buffers, getSize(Ref(*page))).WillOnce(Return(4096));
    ASSERT_TRUE(batch->write(texture, firstBytes, firstRegion));
    ASSERT_TRUE(batch->write(texture, secondBytes, secondRegion));
    EXPECT_CALL(managerMock, submit(Ref(*manager), _, _))
        .WillOnce([&](UploadManager&,
                      std::span<const UploadOperation> writes,
                      std::span<const std::shared_ptr<BufferResource>> pages) {
            EXPECT_EQ(writes.size(), 2);
            EXPECT_EQ(pages.size(), 1);
            if (writes.size() != 2 || pages.size() != 1)
            {
                return panda::Result<panda::submission::CompletionPoint> {panda::submission::CompletionPoint {}};
            }
            const auto& firstWrite = std::get<TextureUpload>(writes[0]);
            const auto& secondWrite = std::get<TextureUpload>(writes[1]);
            EXPECT_TRUE(firstWrite.firstForTexture);
            EXPECT_FALSE(secondWrite.firstForTexture);
            EXPECT_EQ(firstWrite.stagingOffset, 0);
            EXPECT_EQ(secondWrite.stagingOffset, 4);
            EXPECT_EQ(firstWrite.bufferRowLength, 4);
            EXPECT_EQ(secondWrite.bufferRowLength, 4);
            return panda::Result<panda::submission::CompletionPoint> {panda::submission::CompletionPoint {}};
        });
    EXPECT_CALL(textures, commitUpload(Ref(*texture), _));

    EXPECT_TRUE(batch->submit());
}

TEST_F(UploadBatchImplTest, CancelsTextureReservationWhenStagingFails)
{
    auto texture = makeTexture();
    auto batch = makeBatch();
    const auto bytes = std::array {std::byte {1}, std::byte {2}};
    const auto region = panda::submission::TextureUploadRegion {
        .offsetTexels = {0, 0},
        .extent = {1, 1}
    };
    EXPECT_CALL(managerMock, validateTextureWrite(Ref(*manager), texture, _, bytes.size()))
        .WillOnce(
            Return(panda::core::vulkan::upload::TextureUploadLayout {.rowLength = 0, .bufferOffsetAlignment = 4}));
    EXPECT_CALL(textures, reserveUpload(Ref(*texture), _)).WillOnce(Return(panda::Result<void> {}));
    EXPECT_CALL(managerMock, collect(Ref(*manager)))
        .WillOnce(Return(panda::Result<void> {
            std::unexpected {panda::makeError(panda::ErrorCode::DeviceLost, "Controlled collection failure")}}));
    EXPECT_CALL(textures, cancelUpload(Ref(*texture), _));

    const auto result = batch->write(texture, bytes, region);

    ASSERT_FALSE(result);
    EXPECT_EQ(result.error().code, panda::ErrorCode::DeviceLost);
}

TEST_F(UploadBatchImplTest, CancelsGeneratedTextureReservationWhenMipGenerationFails)
{
    auto description = textureDescription();
    description.mipPolicy = panda::resources::TextureMipPolicy::Generate;
    auto texture = makeTexture(description);
    auto batch = makeBatch();
    const auto bytes = std::array {std::byte {1}, std::byte {2}, std::byte {3}};
    const auto region = panda::submission::TextureUploadRegion {
        .extent = {16, 16}
    };
    EXPECT_CALL(managerMock, validateTextureWrite(Ref(*manager), texture, _, bytes.size()))
        .WillOnce(
            Return(panda::core::vulkan::upload::TextureUploadLayout {.rowLength = 0, .bufferOffsetAlignment = 4}));
    EXPECT_CALL(textures, reserveUpload(Ref(*texture), _)).WillOnce(Return(panda::Result<void> {}));
    EXPECT_CALL(textures, getExtent(Ref(*texture))).WillOnce(Return(vk::Extent2D {.width = 16, .height = 16}));
    EXPECT_CALL(textures, cancelUpload(Ref(*texture), _));

    const auto result = batch->write(texture, bytes, region);

    ASSERT_FALSE(result);
    EXPECT_EQ(result.error().code, panda::ErrorCode::InvalidArgument);
}

TEST_F(UploadBatchImplTest, CancelsGeneratedTextureReservationWhenMipStagingFails)
{
    auto description = textureDescription();
    description.mipPolicy = panda::resources::TextureMipPolicy::Generate;
    auto texture = makeTexture(description);
    auto batch = makeBatch();
    const auto bytes = std::vector<std::byte>(std::size_t {1024}, std::byte {0xff});
    const auto region = panda::submission::TextureUploadRegion {
        .extent = {16, 16}
    };
    EXPECT_CALL(managerMock, validateTextureWrite(Ref(*manager), texture, _, bytes.size()))
        .WillOnce(
            Return(panda::core::vulkan::upload::TextureUploadLayout {.rowLength = 0, .bufferOffsetAlignment = 4}));
    EXPECT_CALL(textures, reserveUpload(Ref(*texture), _)).WillOnce(Return(panda::Result<void> {}));
    EXPECT_CALL(textures, getExtent(Ref(*texture)))
        .Times(2)
        .WillRepeatedly(Return(vk::Extent2D {.width = 16, .height = 16}));
    EXPECT_CALL(managerMock, collect(Ref(*manager)))
        .WillOnce(Return(panda::Result<void> {
            std::unexpected {panda::makeError(panda::ErrorCode::DeviceLost, "Generated mip staging failed")}}));
    EXPECT_CALL(textures, cancelUpload(Ref(*texture), _));

    const auto result = batch->write(texture, bytes, region);

    ASSERT_FALSE(result);
    EXPECT_EQ(result.error().code, panda::ErrorCode::DeviceLost);
}

TEST_F(UploadBatchImplTest, RollsBackFailedEnvironmentStagingAndAllowsRetry)
{
    const auto textureDescription = panda::resources::TextureDesc {
        .extent = {16, 16},
        .format = panda::resources::PixelFormat::Rgba16Float,
        .usage = panda::resources::TextureUsage::TransferDestination | panda::resources::TextureUsage::Sampled,
        .mipPolicy = panda::resources::TextureMipPolicy::GenerateSpecularEnvironment,
        .specularEnvironmentSamplesPerTexel = 8,
        .type = panda::resources::TextureType::CubeMap
    };
    auto texture = makeTexture(textureDescription);
    auto destination = makeBuffer(64);
    auto stagingPages = std::array {makeBuffer(4096),
                                    makeBuffer(4096),
                                    makeBuffer(4096),
                                    makeBuffer(4096),
                                    makeBuffer(4096),
                                    makeBuffer(4096)};
    auto batch = makeBatch();
    const auto existingBytes = std::array {std::byte {0x7f}, std::byte {0x7f}};
    auto facePixels = std::vector<std::uint16_t>(std::size_t {1024});
    std::ranges::fill(facePixels, std::uint16_t {0x3c00});
    const auto faceBytes = std::as_bytes(std::span {facePixels});
    auto stagingWrites = std::vector<std::pair<const BufferResource*, std::uint64_t>> {};

    EXPECT_CALL(managerMock, validateWrite(Ref(*manager), destination, 0, existingBytes.size()))
        .WillOnce(Return(panda::Result<void> {}));
    EXPECT_CALL(managerMock, validateTextureWrite(Ref(*manager), texture, _, _))
        .Times(40)
        .WillRepeatedly(
            Return(panda::core::vulkan::upload::TextureUploadLayout {.rowLength = 0, .bufferOffsetAlignment = 4}));
    EXPECT_CALL(textures, getExtent(Ref(*texture)))
        .Times(9)
        .WillRepeatedly(Return(vk::Extent2D {.width = 16, .height = 16}));
    EXPECT_CALL(textures, reserveUpload(Ref(*texture), _)).WillOnce(Return(panda::Result<void> {}));
    EXPECT_CALL(managerMock, collect(Ref(*manager))).Times(34).WillRepeatedly(Return(panda::Result<void> {}));
    EXPECT_CALL(managerMock, createStaging(Ref(*manager), 4096))
        .Times(6)
        .WillOnce(Return(stagingPages.at(0)))
        .WillOnce(Return(stagingPages.at(1)))
        .WillOnce(Return(stagingPages.at(2)))
        .WillOnce(Return(stagingPages.at(3)))
        .WillOnce(Return(stagingPages.at(4)))
        .WillOnce(Return(stagingPages.at(5)));
    EXPECT_CALL(buffers, getSize(_)).Times(33).WillRepeatedly(Return(4096));
    EXPECT_CALL(buffers, writeMapped(_, _, _))
        .Times(34)
        .WillRepeatedly([&](const BufferResource& buffer, std::uint64_t offset, std::span<const std::byte>) {
            stagingWrites.emplace_back(&buffer, offset);
            if (stagingWrites.size() == 4)
            {
                return panda::Result<void> {
                    std::unexpected {panda::makeError(panda::ErrorCode::DeviceLost, "Controlled staging failure")}};
            }
            return panda::Result<void> {};
        });

    ASSERT_TRUE(batch->write(destination, 0, existingBytes));
    for (auto face = std::uint32_t {}; face < 5U; ++face)
    {
        ASSERT_TRUE(batch->write(texture,
                                 faceBytes,
                                 {
                                     .extent = {16, 16},
                                     .arrayLayer = face
        }));
    }
    const auto failed = batch->write(texture,
                                     faceBytes,
                                     {
                                         .extent = {16, 16},
                                         .arrayLayer = 5
    });
    ASSERT_FALSE(failed);
    EXPECT_EQ(failed.error().code, panda::ErrorCode::DeviceLost);
    ASSERT_TRUE(batch->write(texture,
                             faceBytes,
                             {
                                 .extent = {16, 16},
                                 .arrayLayer = 5
    }));

    ASSERT_EQ(stagingWrites.size(), 34U);
    EXPECT_EQ(stagingWrites.at(0), (std::pair {stagingPages.at(0).get(), std::uint64_t {0}}));
    EXPECT_EQ(stagingWrites.at(1), (std::pair {stagingPages.at(0).get(), std::uint64_t {4}}));
    EXPECT_EQ(stagingWrites.at(2), (std::pair {stagingPages.at(1).get(), std::uint64_t {0}}));
    EXPECT_EQ(stagingWrites.at(3), (std::pair {stagingPages.at(1).get(), std::uint64_t {2048}}));
    EXPECT_EQ(stagingWrites.at(4), (std::pair {stagingPages.at(0).get(), std::uint64_t {4}}));
    EXPECT_EQ(stagingWrites.at(5), (std::pair {stagingPages.at(2).get(), std::uint64_t {0}}));
    EXPECT_CALL(managerMock, submit(Ref(*manager), _, _))
        .WillOnce([&](UploadManager&,
                      std::span<const UploadOperation> writes,
                      std::span<const std::shared_ptr<BufferResource>> pagesUsed) {
            EXPECT_EQ(writes.size(), 31U);
            if (writes.size() != 31U)
            {
                return panda::Result<panda::submission::CompletionPoint> {panda::submission::CompletionPoint {}};
            }
            EXPECT_THAT(pagesUsed,
                        testing::ElementsAre(stagingPages.at(0),
                                             stagingPages.at(2),
                                             stagingPages.at(3),
                                             stagingPages.at(4),
                                             stagingPages.at(5)));
            return panda::Result<panda::submission::CompletionPoint> {panda::submission::CompletionPoint {}};
        });
    EXPECT_CALL(textures, commitUpload(Ref(*texture), _));

    EXPECT_TRUE(batch->submit());
}

TEST_F(UploadBatchImplTest, RetriesAfterEnvironmentReservationFailureAndReleasesPendingUpload)
{
    const auto description = panda::resources::TextureDesc {
        .extent = {2, 2},
        .format = panda::resources::PixelFormat::Rgba16Float,
        .usage = panda::resources::TextureUsage::TransferDestination | panda::resources::TextureUsage::Sampled,
        .mipPolicy = panda::resources::TextureMipPolicy::GenerateSpecularEnvironment,
        .specularEnvironmentSamplesPerTexel = 8,
        .type = panda::resources::TextureType::CubeMap
    };
    auto texture = makeTexture(description);
    auto batch = makeBatch();
    auto facePixels = std::array<std::uint16_t, 16> {};
    facePixels.fill(0x3c00);
    const auto faceBytes = std::as_bytes(std::span {facePixels});
    const auto region = panda::submission::TextureUploadRegion {
        .extent = {2, 2}
    };
    EXPECT_CALL(managerMock, validateTextureWrite(Ref(*manager), texture, _, faceBytes.size()))
        .Times(4)
        .WillRepeatedly(
            Return(panda::core::vulkan::upload::TextureUploadLayout {.rowLength = 0, .bufferOffsetAlignment = 4}));
    EXPECT_CALL(textures, getExtent(Ref(*texture)))
        .Times(4)
        .WillRepeatedly(Return(vk::Extent2D {.width = 2, .height = 2}));
    EXPECT_CALL(textures, reserveUpload(Ref(*texture), _))
        .WillOnce(Return(panda::Result<void> {
            std::unexpected {panda::makeError(panda::ErrorCode::DeviceLost, "Reservation failed")}}))
        .WillOnce(Return(panda::Result<void> {}));
    EXPECT_CALL(textures, cancelUpload(Ref(*texture), _));

    const auto reservationFailure = batch->write(texture, faceBytes, region);
    const auto retry = batch->write(texture, faceBytes, region);
    auto secondFaceRegion = region;
    secondFaceRegion.arrayLayer = 1;
    const auto secondFace = batch->write(texture, faceBytes, secondFaceRegion);
    const auto duplicateFace = batch->write(texture, faceBytes, secondFaceRegion);

    ASSERT_FALSE(reservationFailure);
    EXPECT_EQ(reservationFailure.error().code, panda::ErrorCode::DeviceLost);
    EXPECT_TRUE(retry);
    EXPECT_TRUE(secondFace);
    ASSERT_FALSE(duplicateFace);
    EXPECT_EQ(duplicateFace.error().code, panda::ErrorCode::InvalidArgument);
}

TEST_F(UploadBatchImplTest, RejectsNonBaseMipForGeneratedEnvironmentInput)
{
    auto description = textureDescription();
    description.extent = {2, 2};
    description.format = panda::resources::PixelFormat::Rgba16Float;
    description.mipPolicy = panda::resources::TextureMipPolicy::GenerateSpecularEnvironment;
    description.type = panda::resources::TextureType::CubeMap;
    auto texture = makeTexture(description);
    auto batch = makeBatch();
    const auto facePixels = std::array<std::uint16_t, 4> {0x3c00, 0x3c00, 0x3c00, 0x3c00};
    const auto region = panda::submission::TextureUploadRegion {
        .extent = {1, 1},
        .mipLevel = 1
    };

    const auto result = batch->write(texture, std::as_bytes(std::span {facePixels}), region);

    ASSERT_FALSE(result);
    EXPECT_EQ(result.error().code, panda::ErrorCode::InvalidArgument);

    auto invalidFacePixels = std::array<std::uint16_t, 16> {};
    std::ranges::fill(invalidFacePixels, std::uint16_t {0x3c00});
    invalidFacePixels.at(0) = 0x7c00;
    const auto faceBytes = std::as_bytes(std::span {invalidFacePixels});
    EXPECT_CALL(textures, getExtent(Ref(*texture))).WillOnce(Return(vk::Extent2D {.width = 2, .height = 2}));
    EXPECT_CALL(managerMock, validateTextureWrite(Ref(*manager), texture, _, faceBytes.size()))
        .WillOnce(
            Return(panda::core::vulkan::upload::TextureUploadLayout {.rowLength = 0, .bufferOffsetAlignment = 4}));

    const auto invalidRadiance = batch->write(texture,
                                              faceBytes,
                                              {
                                                  .extent = {2, 2}
    });

    ASSERT_FALSE(invalidRadiance);
    EXPECT_EQ(invalidRadiance.error().code, panda::ErrorCode::InvalidArgument);
}
