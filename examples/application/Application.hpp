#pragma once

#include <span>

namespace panda::application
{
[[nodiscard]] auto run(std::span<char*> arguments) -> int;
}
