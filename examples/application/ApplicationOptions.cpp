#include "ApplicationOptions.hpp"

#include <expected>
#include <filesystem>
#include <panda/base/Error.hpp>
#include <span>
#include <string_view>
#include <utility>

namespace panda::application
{
namespace
{
auto setOption(ApplicationOptions& options, std::string_view argument, std::filesystem::path path) -> Result<void>
{
    if (argument == "--load")
    {
        options.load = std::move(path);
    }
    else if (argument == "--save")
    {
        options.save = std::move(path);
    }
    else if (argument == "--import")
    {
        options.model = std::move(path);
    }
    else
    {
        return std::unexpected {makeError(ErrorCode::InvalidArgument, "Unknown application option")};
    }
    return {};
}
}

auto parseApplicationOptions(std::span<char*> arguments) -> Result<ApplicationOptions>
{
    auto options = ApplicationOptions {};
    auto remaining = arguments.subspan(1);
    while (!remaining.empty())
    {
        const auto argument = std::string_view {remaining.front()};
        remaining = remaining.subspan(1);
        if (remaining.empty())
        {
            return std::unexpected {makeError(ErrorCode::InvalidArgument, "Every option requires a path")};
        }
        auto path = std::filesystem::path {remaining.front()};
        remaining = remaining.subspan(1);
        if (auto result = setOption(options, argument, std::move(path)); !result)
        {
            return std::unexpected {std::move(result.error())};
        }
    }
    if (options.load && options.model)
    {
        return std::unexpected {makeError(ErrorCode::InvalidArgument, "--import cannot be combined with --load")};
    }
    return options;
}
}
