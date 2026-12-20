#pragma once

/// @file
/// Engine-bound Vulkan compute program created from validated SPIR-V.

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <panda/Error.hpp>
#include <panda/shaders/ShaderCode.hpp>

namespace vk::raii
{
class Device;
}

namespace panda::compute
{
class ComputeProgram;
}

namespace std
{
template <>
struct hash<panda::compute::ComputeProgram>;
}

namespace panda::resources
{
class ResourceManager;
}

namespace panda::detail
{
struct ComputeProgramState;
class ComputeCommand;
}

namespace panda::compute
{
class ComputeManager;

/// @brief Description of one compute-stage SPIR-V module.
struct ComputeProgramDesc
{
    shaders::ShaderCode compute;  ///< Compute entry point and diagnostic label.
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
    /// @brief Compares whether two handles retain the same compute pipeline.
    [[nodiscard]] auto operator==(const ComputeProgram& other) const noexcept -> bool;

private:
    friend class resources::ResourceManager;
    friend class ComputeManager;
    friend class panda::detail::ComputeCommand;
    friend struct std::hash<panda::compute::ComputeProgram>;

    [[nodiscard]] static auto create(const vk::raii::Device& device,
                                     std::uint32_t maxPushConstantsSize,
                                     const ComputeProgramDesc& description) -> Result<ComputeProgram>;
    [[nodiscard]] auto snapshot() const noexcept -> std::shared_ptr<const panda::detail::ComputeProgramState>;

    explicit ComputeProgram(std::shared_ptr<const panda::detail::ComputeProgramState> state);

    std::shared_ptr<const panda::detail::ComputeProgramState> _state;
    std::uint64_t _id {0};
};
}

namespace std
{
template <>
/// @brief Hashes ComputeProgram handles for unordered containers.
struct hash<panda::compute::ComputeProgram>
{
    /// @brief Computes a hash consistent with ComputeProgram equality.
    /// @param program ComputeProgram handle to hash.
    /// @return Hash value for the compute pipeline identity.
    [[nodiscard]] auto operator()(const panda::compute::ComputeProgram& program) const noexcept -> std::size_t;
};
}
