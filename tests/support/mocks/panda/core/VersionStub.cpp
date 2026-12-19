#include <panda/Panda.hpp>
#include <string_view>

#include "ScopedMock.hpp"
#include "VersionMock.hpp"

namespace panda
{
auto getVersion() noexcept -> std::string_view
{
    return test::ScopedMock<test::VersionMock>::getActiveMock().getVersion();
}
}
