#pragma once

#include <filesystem>
#include <optional>
#include <panda/base/Error.hpp>
#include <span>

namespace panda::application
{
/// Command-line paths used to load, save or replace the example's initial model.
struct ApplicationOptions
{
    std::optional<std::filesystem::path> load;
    std::optional<std::filesystem::path> save;
    std::optional<std::filesystem::path> model;
};

/// Parses argv-style arguments; each supported option consumes one following path.
[[nodiscard]] auto parseApplicationOptions(std::span<char*> arguments) -> Result<ApplicationOptions>;
}
