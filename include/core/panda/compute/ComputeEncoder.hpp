#pragma once

/// @file
/// Bounded recorder for one application-driven Vulkan compute submission.

#include <cstddef>
#include <cstdint>
#include <panda/base/Error.hpp>
#include <span>

namespace panda
{
namespace detail
{
class ComputeCommand;
}

class ComputeManager;

/// @brief Bounded recorder borrowed by a compute callback while one batch is built.
class ComputeEncoder final
{
public:
    ComputeEncoder(const ComputeEncoder&) = delete;
    auto operator=(const ComputeEncoder&) -> ComputeEncoder& = delete;
    ComputeEncoder(ComputeEncoder&&) = delete;
    auto operator=(ComputeEncoder&&) -> ComputeEncoder& = delete;
    ~ComputeEncoder() = default;

    /// @brief Records one dispatch using application-selected workgroup counts.
    /// @return Success, or InvalidArgument/Unsupported when counts exceed device limits.
    [[nodiscard]] auto dispatch(std::uint32_t x, std::uint32_t y, std::uint32_t z) -> Result<void>;

    /// @brief Sets bytes for subsequent dispatches from the shader's reflected push-constant block.
    /// The byte count must exactly match the block; the value remains active until replaced.
    [[nodiscard]] auto setPushConstants(std::span<const std::byte> bytes) -> Result<void>;

private:
    friend class ComputeManager;
    friend class detail::ComputeCommand;

    explicit ComputeEncoder(detail::ComputeCommand& command) noexcept;

    detail::ComputeCommand* _command;
};
}
