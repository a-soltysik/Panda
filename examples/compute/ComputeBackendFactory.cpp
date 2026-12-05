#include <memory>
#include <panda/diagnostics/Assert.hpp>
#include <string_view>

#include "ComputeBackend.hpp"

namespace demo::compute
{
auto parseBackendKind(std::string_view name) -> BackendKind
{
    if (name == "vulkan")
    {
        return BackendKind::Vulkan;
    }
    if (name == "cuda")
    {
        return BackendKind::Cuda;
    }
    panda::panic("Compute backend must be 'vulkan' or 'cuda'");
}

auto createBackend(panda::Engine& engine, BackendKind kind) -> std::unique_ptr<ComputeBackend>
{
    switch (kind)
    {
    case BackendKind::Vulkan:
        return createVulkanBackend(engine);
    case BackendKind::Cuda:
        return createCudaBackend(engine);
    }
    panda::panic("Compute backend is invalid");
}
}
