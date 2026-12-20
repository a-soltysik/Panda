// clang-format off
#include "VulkanHpp.hpp" // IWYU pragma: keep
// clang-format on

#include <cstddef>
#include <cstdint>
#include <memory>
#include <panda/Error.hpp>
#include <panda/compute/ComputeBatch.hpp>
#include <panda/submission/CompletionPoint.hpp>
#include <span>
#include <utility>

#include "ComputeBatchImpl.hpp"

namespace panda::compute
{
ComputeBatch::ComputeBatch(std::unique_ptr<detail::ComputeBatchImpl> implementation)
    : _implementation {std::move(implementation)}
{
}

ComputeBatch::ComputeBatch(ComputeBatch&& other) noexcept = default;
auto ComputeBatch::operator=(ComputeBatch&& other) noexcept -> ComputeBatch& = default;
ComputeBatch::~ComputeBatch() = default;

auto ComputeBatch::setPushConstants(std::span<const std::byte> bytes) -> Result<void>
{
    return _implementation->setPushConstants(bytes);
}

auto ComputeBatch::dispatch(std::uint32_t x, std::uint32_t y, std::uint32_t z) -> Result<void>
{
    return _implementation->dispatch(x, y, z);
}

auto ComputeBatch::submit() -> Result<panda::submission::CompletionPoint>
{
    auto submitted = _implementation->submit();
    if (submitted)
    {
        _implementation.reset();
    }
    return submitted;
}
}
