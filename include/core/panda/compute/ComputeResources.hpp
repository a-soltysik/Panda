#pragma once

/// @file
/// Application-owned storage-buffer ranges for one compute submission.

#include <memory>
#include <panda/resources/BufferRange.hpp>
#include <span>
#include <string>
#include <vector>

namespace panda::compute
{
/// @brief One same-Engine buffer range matched to a reflected GLSL descriptor name.
struct ComputeBufferBinding
{
    /// GLSL storage-buffer instance name preserved in SPIR-V reflection.
    std::string name;
    /// Storage usage, Engine ownership, offset alignment and bounds are validated when a batch is created.
    resources::BufferRange range;
};

/// @brief Immutable owning snapshot of storage buffers validated when used to create a compute batch.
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
