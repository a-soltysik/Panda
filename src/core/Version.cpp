// clang-format off
#include "VulkanHpp.hpp" // IWYU pragma: keep
// clang-format on

#include "panda/Version.hpp"

#include <string_view>

namespace panda
{

auto getVersion() noexcept -> std::string_view
{
    constexpr auto versionText = std::string_view {PANDA_VERSION_TEXT};
    return versionText;
}

}
