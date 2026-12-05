#pragma once

/// @file
/// Application-owned storage-buffer ranges for one compute submission.

#include <cstdint>
#include <memory>
#include <panda/resources/Buffer.hpp>
#include <span>
#include <string>
#include <vector>

namespace panda
{
/// @brief One same-Engine buffer range matched to a reflected GLSL descriptor name.
struct ComputeBufferBinding
{
    /// GLSL storage-buffer instance name preserved in SPIR-V reflection.
    std::string name;
    /// Buffer range. Usage, ownership, offset alignment and bounds are validated when submitted.
    Buffer buffer;
    /// Byte offset respecting the device storage-buffer alignment.
    std::uint64_t offset {};
    /// Nonzero byte range visible to the compute shader.
    std::uint64_t size {};
};

/// @brief Immutable owning snapshot of storage buffers bound to a compute program.
class ComputeResources final
{
public:
    /// @brief Creates an empty snapshot.
    ComputeResources() = default;

    /// @brief Takes ownership of the bindings. Copies share the retained buffer handles.
    explicit ComputeResources(std::vector<ComputeBufferBinding> bindings);

    /// @brief Borrows bindings while an owning snapshot remains alive.
    [[nodiscard]] auto getBindings() const noexcept -> std::span<const ComputeBufferBinding>;

private:
    std::shared_ptr<const std::vector<ComputeBufferBinding>> _bindings;
};
}
