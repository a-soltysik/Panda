#pragma once

#include <cstddef>
#include <panda/geometry/Geometry.hpp>
#include <vector>

namespace panda_bench
{
[[nodiscard]] auto createReferenceGeometry() -> panda::geometry::Geometry;
[[nodiscard]] auto createReferenceChecker() -> std::vector<std::byte>;
}
