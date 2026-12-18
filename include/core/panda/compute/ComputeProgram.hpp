#pragma once

/// @file
/// Engine-bound Vulkan compute program created from validated SPIR-V.

#include <cstdint>
#include <memory>
#include <panda/base/Error.hpp>
#include <panda/shaders/ShaderCode.hpp>

namespace vk::raii
{
class Device;
}

namespace panda
{
class ResourceManager;
class ComputeManager;

namespace detail
{
struct ComputeProgramState;
class ComputeCommand;
}

/// @brief Description of one compute-stage SPIR-V module.
struct ComputeProgramDesc
{
    ShaderCode compute;  ///< Compute entry point and diagnostic label.
};

/// @brief Copyable immutable compute pipeline owner. Engine outlives every copy.
class ComputeProgram final
{
public:
    /// @brief Creates an empty handle.
    ComputeProgram() = default;

    /// @brief Reports whether this handle owns a compute pipeline.
    [[nodiscard]] auto isValid() const noexcept -> bool;

    /// @brief Process-local resource ID shared by copies of this handle; empty handles return zero.
    [[nodiscard]] auto getId() const noexcept -> std::uint64_t;

private:
    friend class ResourceManager;
    friend class ComputeManager;
    friend class detail::ComputeCommand;

    [[nodiscard]] static auto create(const vk::raii::Device& device,
                                     std::uint32_t maxPushConstantsSize,
                                     const ComputeProgramDesc& description) -> Result<ComputeProgram>;
    [[nodiscard]] auto snapshot() const noexcept -> std::shared_ptr<const detail::ComputeProgramState>;

    explicit ComputeProgram(std::shared_ptr<const detail::ComputeProgramState> state);

    std::shared_ptr<const detail::ComputeProgramState> _state;
    std::uint64_t _id {0};
};
}
