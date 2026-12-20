#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <panda/Engine.hpp>
#include <panda/Error.hpp>
#include <panda/diagnostics/Assert.hpp>
#include <panda/diagnostics/log/Logger.hpp>
#include <panda/geometry/Geometry.hpp>
#include <panda/resources/Mesh.hpp>
#include <panda/submission/CompletionPoint.hpp>
#include <panda/submission/UploadBatch.hpp>
#include <span>
#include <utility>
#include <variant>
#include <vector>

#include "LogCapture.hpp"
#include "TestGeometry.hpp"

namespace
{
constexpr auto vertices = std::array {
    std::array {0.0F, 0.0F, 0.0F},
     std::array {1.0F, 0.0F, 0.0F},
     std::array {0.0F, 1.0F, 0.0F}
};
constexpr auto indices = std::array<std::uint16_t, 3> {0, 1, 2};
const auto vertexBytes = std::as_bytes(std::span {vertices});
const auto indexBytes = std::as_bytes(std::span {indices});

auto indexedDescription() -> panda::resources::MeshDesc
{
    return {
        .vertexCount = static_cast<std::uint32_t>(vertices.size()),
        .vertexStrideBytes = static_cast<std::uint32_t>(sizeof(vertices.front())),
        .indices = panda::resources::MeshIndexDesc {.count = static_cast<std::uint32_t>(indices.size()),
                                                    .type = panda::resources::MeshIndexType::UInt16},
        .attributes = {}
    };
}

auto nonIndexedDescription() -> panda::resources::MeshDesc
{
    return {.vertexCount = static_cast<std::uint32_t>(vertices.size()),
            .vertexStrideBytes = static_cast<std::uint32_t>(sizeof(vertices.front())),
            .indices = std::nullopt,
            .attributes = {}};
}

class MeshSystem : public testing::Test
{
protected:
    void SetUp() override
    {
        auto created = panda::Engine::create({.applicationName = "Panda mesh smoke", .enableValidation = true});
        if (!created && created.error().code == panda::ErrorCode::Unsupported)
        {
            GTEST_SKIP() << created.error().message;
        }
        ASSERT_TRUE(created) << created.error().message;
        context.emplace(std::move(*created));
    }

    void TearDown() override
    {
        context.reset();
        const auto error = std::ranges::find_if(records.entries, [](const auto& entry) {
            return entry.level == panda::log::Level::Error;
        });
        EXPECT_EQ(error, records.entries.end()) << (error == records.entries.end() ? "" : error->message);
    }

    auto activeEngine() -> panda::Engine&
    {
        return panda::expect(context, "Mesh system test has no initialized Engine");
    }

    void uploadAndWait(panda::resources::Mesh& mesh, std::span<const std::byte> indicesToUpload = {})
    {
        auto batch = activeEngine().getSubmissionManager().createUploadBatch();
        ASSERT_TRUE(batch.write(mesh, vertexBytes, indicesToUpload));
        const auto submitted = batch.submit();
        ASSERT_TRUE(submitted) << submitted.error().message;
        mesh = panda::resources::Mesh {};
        const auto waited = activeEngine().getSubmissionManager().waitCompletion(*submitted, std::chrono::seconds {10});
        ASSERT_TRUE(waited) << waited.error().message;
        EXPECT_EQ(*waited, panda::submission::WaitStatus::Completed);
    }

    panda::test::LogRecords records;
    panda::test::ProcessSinkRegistration capture {records};
    std::optional<panda::Engine> context;
};
}

TEST_F(MeshSystem, UploadsIndexedMeshAndRetainsItsBuffersThroughCompletion)
{
    auto created = activeEngine().getResourceManager().createMesh(indexedDescription());
    if (!created && created.error().code == panda::ErrorCode::Unsupported)
    {
        GTEST_SKIP() << created.error().message;
    }
    ASSERT_TRUE(created) << created.error().message;
    auto mesh = std::move(*created);
    EXPECT_EQ(mesh.getVertexCount(), indexedDescription().vertexCount);
    EXPECT_EQ(mesh.getVertexStrideBytes(), indexedDescription().vertexStrideBytes);
    EXPECT_EQ(mesh.getVertexSizeBytes(), vertexBytes.size());
    EXPECT_EQ(mesh.getIndexCount(), indices.size());
    EXPECT_EQ(mesh.getIndexType(), std::optional {panda::resources::MeshIndexType::UInt16});
    EXPECT_EQ(mesh.getIndexSizeBytes(), indexBytes.size());

    uploadAndWait(mesh, indexBytes);

    EXPECT_FALSE(mesh.isValid());
}

TEST_F(MeshSystem, UploadsNonIndexedMeshWithoutIndexBytes)
{
    auto created = activeEngine().getResourceManager().createMesh(nonIndexedDescription());
    ASSERT_TRUE(created) << created.error().message;
    auto mesh = std::move(*created);
    EXPECT_EQ(mesh.getVertexCount(), nonIndexedDescription().vertexCount);
    EXPECT_EQ(mesh.getVertexSizeBytes(), vertexBytes.size());
    EXPECT_EQ(mesh.getIndexCount(), 0);
    EXPECT_FALSE(mesh.getIndexType());
    EXPECT_EQ(mesh.getIndexSizeBytes(), 0);

    uploadAndWait(mesh);

    EXPECT_FALSE(mesh.isValid());
}

TEST_F(MeshSystem, UploadsIndexedGeometry)
{
    const auto geometry = panda::test::makeTestTriangleGeometry();
    auto mesh = activeEngine().getResourceManager().createMeshForGeometry(geometry);
    ASSERT_TRUE(mesh) << mesh.error().message;
    EXPECT_EQ(mesh->getIndexType(), panda::resources::MeshIndexType::UInt16);
    auto batch = activeEngine().getSubmissionManager().createUploadBatch();
    const auto written = batch.write(*mesh, geometry);
    ASSERT_TRUE(written) << written.error().message;
    const auto submitted = batch.submit();
    ASSERT_TRUE(submitted) << submitted.error().message;
    const auto waited = activeEngine().getSubmissionManager().waitCompletion(*submitted, std::chrono::seconds {10});
    ASSERT_TRUE(waited) << waited.error().message;
    EXPECT_EQ(*waited, panda::submission::WaitStatus::Completed);
}

TEST_F(MeshSystem, UploadsApplicationOwnedNonIndexedGeometry)
{
    auto geometry = panda::test::makeTestTriangleGeometry();
    geometry.indices = std::vector<std::uint16_t> {};
    auto mesh = activeEngine().getResourceManager().createMeshForGeometry(geometry);
    ASSERT_TRUE(mesh) << mesh.error().message;
    EXPECT_FALSE(mesh->getIndexType());
    auto batch = activeEngine().getSubmissionManager().createUploadBatch();
    const auto written = batch.write(*mesh, geometry);
    ASSERT_TRUE(written) << written.error().message;
    const auto submitted = batch.submit();
    ASSERT_TRUE(submitted) << submitted.error().message;
    const auto waited = activeEngine().getSubmissionManager().waitCompletion(*submitted, std::chrono::seconds {10});
    ASSERT_TRUE(waited) << waited.error().message;
    EXPECT_EQ(*waited, panda::submission::WaitStatus::Completed);
}

TEST_F(MeshSystem, RejectsGeometryWithMismatchedIndexType)
{
    const auto geometry = panda::test::makeTestTriangleGeometry();
    const auto& cubeIndices = std::get<std::vector<std::uint16_t>>(geometry.indices);
    const auto description = panda::resources::MeshDesc {
        .vertexCount = static_cast<std::uint32_t>(geometry.vertices.size()),
        .vertexStrideBytes = sizeof(panda::geometry::MeshVertex),
        .indices = panda::resources::MeshIndexDesc {.count = static_cast<std::uint32_t>(cubeIndices.size()),
                                                    .type = panda::resources::MeshIndexType::UInt32},
        .attributes = {}
    };
    auto mesh = activeEngine().getResourceManager().createMesh(description);
    ASSERT_TRUE(mesh) << mesh.error().message;
    auto batch = activeEngine().getSubmissionManager().createUploadBatch();
    const auto written = batch.write(*mesh, geometry);
    ASSERT_FALSE(written);
    EXPECT_EQ(written.error().code, panda::ErrorCode::InvalidArgument);
}

TEST_F(MeshSystem, RejectsGeometryWithOutOfRangeIndex)
{
    auto geometry = panda::test::makeTestTriangleGeometry();
    geometry.indices = std::vector<std::uint32_t> {0, 1, 3};
    auto mesh = activeEngine().getResourceManager().createMeshForGeometry(geometry);
    ASSERT_TRUE(mesh) << mesh.error().message;
    EXPECT_EQ(mesh->getIndexType(), panda::resources::MeshIndexType::UInt32);
    auto batch = activeEngine().getSubmissionManager().createUploadBatch();
    const auto written = batch.write(*mesh, geometry);
    ASSERT_FALSE(written);
    EXPECT_EQ(written.error().code, panda::ErrorCode::InvalidArgument);
    std::get<std::vector<std::uint32_t>>(geometry.indices)[2] = 2;
    const auto retried = batch.write(*mesh, geometry);
    ASSERT_TRUE(retried) << retried.error().message;
    const auto submitted = batch.submit();
    ASSERT_TRUE(submitted) << submitted.error().message;
    const auto waited = activeEngine().getSubmissionManager().waitCompletion(*submitted, std::chrono::seconds {10});
    ASSERT_TRUE(waited) << waited.error().message;
    EXPECT_EQ(*waited, panda::submission::WaitStatus::Completed);
}

TEST_F(MeshSystem, RejectsThirtyTwoBitGeometryForSixteenBitMeshOfSameByteSize)
{
    auto geometry = panda::test::makeTestTriangleGeometry();
    geometry.indices = std::vector<std::uint32_t> {0, 1, 2};
    const auto description = panda::resources::MeshDesc {
        .vertexCount = 3,
        .vertexStrideBytes = sizeof(panda::geometry::MeshVertex),
        .indices = panda::resources::MeshIndexDesc {.count = 6, .type = panda::resources::MeshIndexType::UInt16},
        .attributes = {}
    };
    auto mesh = activeEngine().getResourceManager().createMesh(description);
    ASSERT_TRUE(mesh) << mesh.error().message;
    auto batch = activeEngine().getSubmissionManager().createUploadBatch();
    const auto written = batch.write(*mesh, geometry);
    ASSERT_FALSE(written);
    EXPECT_EQ(written.error().code, panda::ErrorCode::InvalidArgument);
}
