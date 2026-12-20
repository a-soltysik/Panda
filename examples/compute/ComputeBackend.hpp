#pragma once

#include <cstdint>
#include <memory>
#include <panda/resources/Buffer.hpp>

namespace panda
{
class Engine;
}

namespace demo::compute
{
enum class BackendKind : std::uint8_t
{
    Vulkan,
    Cuda
};

class ComputeBackend
{
public:
    ComputeBackend() = default;
    ComputeBackend(const ComputeBackend&) = delete;
    auto operator=(const ComputeBackend&) -> ComputeBackend& = delete;
    ComputeBackend(ComputeBackend&&) = delete;
    auto operator=(ComputeBackend&&) -> ComputeBackend& = delete;
    virtual ~ComputeBackend() = default;

    [[nodiscard]] virtual auto getBuffer() const -> panda::resources::Buffer = 0;
    virtual void update(float deltaSeconds) = 0;
};

[[nodiscard]] auto cudaBackendAvailable() noexcept -> bool;
[[nodiscard]] auto createVulkanBackend(const panda::Engine& engine) -> std::unique_ptr<ComputeBackend>;
[[nodiscard]] auto createCudaBackend(panda::Engine& engine) -> std::unique_ptr<ComputeBackend>;
}
