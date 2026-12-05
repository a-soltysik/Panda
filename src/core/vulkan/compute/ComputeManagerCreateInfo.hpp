#pragma once

#include <cstdint>

namespace vk::raii
{
class Device;
}

namespace panda::detail
{
class SubmissionQueue;
}

namespace panda::core::vulkan
{
namespace resources
{
class MemoryPool;
}

namespace upload
{
class UploadManager;
}

namespace compute
{
struct ComputeManagerCreateInfo
{
    const vk::raii::Device& device;
    resources::MemoryPool& pool;
    ::panda::detail::SubmissionQueue& submissions;
    upload::UploadManager& uploads;
    std::uint32_t queueFamily;
};
}
}
