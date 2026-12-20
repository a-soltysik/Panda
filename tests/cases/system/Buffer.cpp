#include <gtest/gtest.h>

#include <algorithm>
#include <functional>
#include <panda/Engine.hpp>
#include <panda/Error.hpp>
#include <panda/diagnostics/log/Logger.hpp>
#include <panda/resources/Buffer.hpp>
#include <utility>

#include "LogCapture.hpp"

namespace
{
template <typename Handle>
void expectSameHandleIdentity(const Handle& left, const Handle& right)
{
    EXPECT_EQ(left, right);
    EXPECT_EQ(std::hash<Handle> {}(left), std::hash<Handle> {}(right));
}

auto verifyBufferHandleIdentity(panda::resources::Buffer& handle, const panda::resources::Buffer& distinct) -> bool
{
    if (!handle.isValid())
    {
        return false;
    }
    auto copy = handle;
    expectSameHandleIdentity(copy, handle);
    if (!copy.isValid() || copy == distinct || copy.getSizeBytes() != 257)
    {
        return false;
    }
    handle = panda::resources::Buffer {};
    expectSameHandleIdentity(handle, panda::resources::Buffer {});
    if (handle.isValid())
    {
        return false;
    }
    const auto identity = copy;
    auto movedBuffer = std::move(copy);
    if (!movedBuffer.isValid())
    {
        return false;
    }
    expectSameHandleIdentity(movedBuffer, identity);
    movedBuffer = panda::resources::Buffer {};
    expectSameHandleIdentity(movedBuffer, panda::resources::Buffer {});
    return !movedBuffer.isValid();
}

void exerciseOwnership(panda::Engine& context)
{
    auto created = context.getResourceManager().createBuffer(
        {.sizeBytes = 257, .usage = ::panda::resources::BufferUsage::Storage});
    ASSERT_TRUE(created) << created.error().message;
    auto second = context.getResourceManager().createBuffer(
        {.sizeBytes = 257, .usage = ::panda::resources::BufferUsage::Storage});
    ASSERT_TRUE(second) << second.error().message;
    EXPECT_TRUE(verifyBufferHandleIdentity(*created, *second));
    auto moved = std::move(context);
    // isValid explicitly supports a moved-from Engine.
    // NOLINTNEXTLINE(bugprone-use-after-move,hicpp-invalid-access-moved)
    EXPECT_FALSE(context.isValid());
    *second = panda::resources::Buffer {};
}

class BufferSystem : public testing::Test
{
};
}

TEST_F(BufferSystem, CreatesAndReleasesPublicOwnersWithoutValidationErrors)
{
    auto records = panda::test::LogRecords {};
    const auto capture = panda::test::ProcessSinkRegistration {records};
    {
        auto context = panda::Engine::create({.applicationName = "Panda buffer smoke", .enableValidation = true});
        if (!context && context.error().code == panda::ErrorCode::Unsupported)
        {
            GTEST_SKIP() << context.error().message;
        }
        ASSERT_TRUE(context) << context.error().message;
        exerciseOwnership(*context);
    }
    EXPECT_FALSE(std::ranges::any_of(records.entries, [](const auto& entry) {
        return entry.level == panda::log::Level::Error;
    }));
}
