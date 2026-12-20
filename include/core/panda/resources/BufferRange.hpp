#pragma once

/// @file
/// Shared buffer range used by graphics and compute bindings.

#include <cstdint>
#include <panda/resources/Buffer.hpp>

namespace panda::resources
{
/// @brief A byte range in an Engine-owned GPU buffer.
struct BufferRange
{
    /// Buffer retained by the binding snapshot.
    Buffer buffer;
    /// Byte offset respecting the device-specific alignment for the binding.
    std::uint64_t offsetBytes {};
    /// Nonzero byte range visible to the shader.
    std::uint64_t sizeBytes;
};
}
