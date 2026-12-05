#include <cstddef>
#include <cstdint>
#include <panda/base/Error.hpp>
#include <panda/compute/ComputeEncoder.hpp>
#include <span>

#include "vulkan/compute/ComputeCommand.hpp"

namespace panda
{
ComputeEncoder::ComputeEncoder(detail::ComputeCommand& command) noexcept
    : _command {&command}
{
}

auto ComputeEncoder::dispatch(std::uint32_t x, std::uint32_t y, std::uint32_t z) -> Result<void>
{
    return _command->dispatch(x, y, z);
}

auto ComputeEncoder::setPushConstants(std::span<const std::byte> bytes) -> Result<void>
{
    return _command->setPushConstants(bytes);
}
}
