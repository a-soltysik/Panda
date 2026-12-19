#pragma once

/// @file
/// Scene-scoped object identifiers.

#include <cstdint>
#include <panda/base/StrongAlias.hpp>

namespace panda::scene
{
namespace detail
{
struct ObjectIdTag;
}

/// @brief 64-bit identifier for one object, unique within a Scene's lifetime.
/// Its unsigned numeric value is stored unchanged in scene documents.
using ObjectId = StrongAlias<std::uint64_t, detail::ObjectIdTag>;
}
