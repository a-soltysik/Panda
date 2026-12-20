#pragma once

/// @file
/// Borrowed SPIR-V code shared by graphics and compute program descriptions.

#include <cstdint>
#include <span>
#include <string_view>

namespace panda::shaders
{
/// @brief Borrowed validated SPIR-V and its diagnostic identity.
struct ShaderCode
{
    std::span<const std::uint32_t> words;  ///< Aligned SPIR-V words valid through the factory call.
    std::string_view label;                ///< Application name or embedded resource key for diagnostics.
};
}
