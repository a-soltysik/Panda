#pragma once

#include <cstdint>

namespace panda::detail
{
[[nodiscard]] auto allocateResourceId() noexcept -> std::uint64_t;
}
