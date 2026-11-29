#include "ResourceId.hpp"

#include <atomic>
#include <cstdint>
#include <panda/diagnostics/Assert.hpp>

namespace panda::detail
{
auto allocateResourceId() noexcept -> std::uint64_t
{
    static auto next = std::atomic<std::uint64_t> {1};
    const auto id = next.fetch_add(1, std::memory_order_relaxed);
    expect(id != 0, "Resource IDs exhausted");
    return id;
}
}
