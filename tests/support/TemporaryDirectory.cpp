#include "TemporaryDirectory.hpp"

#include <chrono>
#include <filesystem>
#include <format>
#include <panda/diagnostics/Assert.hpp>
#include <system_error>
#include <tuple>

namespace panda::test
{
TemporaryDirectory::TemporaryDirectory()
    : _path {std::filesystem::temp_directory_path() /
             std::format("panda-test-{}", std::chrono::steady_clock::now().time_since_epoch().count())}
{
    panda::expect(std::filesystem::create_directory(_path), "Cannot create temporary test directory");
}

TemporaryDirectory::~TemporaryDirectory() noexcept
{
    try
    {
        auto error = std::error_code {};
        std::ignore = std::filesystem::remove_all(_path, error);
        panda::expect(!error, "Cannot remove temporary test directory");
    }
    catch (...)
    {
        panda::panic("Temporary test directory cleanup threw an exception");
    }
}

auto TemporaryDirectory::getPath() const noexcept -> const std::filesystem::path&
{
    return _path;
}
}
