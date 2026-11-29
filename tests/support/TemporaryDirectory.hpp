#pragma once

#include <filesystem>

namespace panda::test
{
class TemporaryDirectory final
{
public:
    TemporaryDirectory();
    TemporaryDirectory(const TemporaryDirectory&) = delete;
    TemporaryDirectory(TemporaryDirectory&&) = delete;
    auto operator=(const TemporaryDirectory&) -> TemporaryDirectory& = delete;
    auto operator=(TemporaryDirectory&&) -> TemporaryDirectory& = delete;
    ~TemporaryDirectory() noexcept;

    [[nodiscard]] auto getPath() const noexcept -> const std::filesystem::path&;

private:
    std::filesystem::path _path;
};
}
