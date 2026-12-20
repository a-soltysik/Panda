#pragma once

// clang-format off
#include "VulkanHpp.hpp" // IWYU pragma: keep
#include <vulkan/vulkan.hpp>
// clang-format on

#include <gmock/gmock.h>

#include <cstdint>
#include <panda/Error.hpp>
#include <panda/submission/CompletionPoint.hpp>

namespace panda::test
{
class SubmissionQueueMock
{
public:
    // gMock cannot generate trailing-return declarations.
    // NOLINTBEGIN(modernize-use-trailing-return-type)
    MOCK_METHOD(void, construct, (const vk::raii::Device&, std::uint32_t), ());
    MOCK_METHOD(panda::Result<void>, initialize, (vk::PhysicalDevice), ());
    MOCK_METHOD(panda::Result<void>, prepareSubmit, (), ());
    MOCK_METHOD(panda::Result<std::uint64_t>, submit, (vk::CommandBuffer, vk::Semaphore, vk::Semaphore), ());
    MOCK_METHOD(panda::Result<std::uint64_t>,
                submitExternalWait,
                (vk::CommandBuffer, vk::Semaphore, std::uint64_t),
                ());
    MOCK_METHOD(panda::Result<std::uint64_t>,
                submitExternalSignal,
                (vk::CommandBuffer, vk::Semaphore, std::uint64_t),
                ());
    MOCK_METHOD(panda::submission::CompletionPoint, getPoint, (std::uint64_t), ());
    MOCK_METHOD(std::uint64_t, getCompletedValue, (), (const));
    MOCK_METHOD(bool, isDeviceLost, (), (const));
    MOCK_METHOD(panda::Result<bool>, poll, (panda::submission::CompletionPoint), ());
    MOCK_METHOD(panda::Result<panda::submission::WaitStatus>,
                wait,
                (panda::submission::CompletionPoint, std::uint64_t),
                ());
    MOCK_METHOD(panda::Result<panda::submission::WaitStatus>, waitValue, (std::uint64_t, std::uint64_t), ());
    MOCK_METHOD(panda::Result<void>,
                validateCompletionCoversRender,
                (panda::submission::CompletionPoint, std::uint64_t),
                (const));
    // NOLINTEND(modernize-use-trailing-return-type)
};
}
