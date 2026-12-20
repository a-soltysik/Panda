#include <memory>
#include <panda/compute/ComputeResources.hpp>
#include <span>
#include <utility>
#include <vector>

namespace panda::compute
{
ComputeResources::ComputeResources(std::vector<ComputeBufferBinding> bindings)
    : _bindings {std::make_shared<const std::vector<ComputeBufferBinding>>(std::move(bindings))}
{
}

auto ComputeResources::getBindings() const noexcept -> std::span<const ComputeBufferBinding>
{
    return _bindings ? std::span {*_bindings} : std::span<const ComputeBufferBinding> {};
}
}
