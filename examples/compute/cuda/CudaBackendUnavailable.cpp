#include <panda/diagnostics/Assert.hpp>

#include "ComputeBackend.hpp"

namespace demo::compute
{
auto createCudaBackend(panda::Engine&) -> std::unique_ptr<ComputeBackend>
{
    panda::panic("This build does not include the optional CUDA backend");
}

auto cudaBackendAvailable() noexcept -> bool
{
    return false;
}
}
