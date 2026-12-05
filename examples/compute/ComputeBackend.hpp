#pragma once

#include <cstdint>
#include <memory>
#include <panda/resources/Buffer.hpp>
#include <string_view>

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

/// @brief Application-facing operations common to the Vulkan and CUDA examples.
class ComputeBackend
{
public:
    ComputeBackend() = default;
    ComputeBackend(const ComputeBackend&) = delete;
    auto operator=(const ComputeBackend&) -> ComputeBackend& = delete;
    ComputeBackend(ComputeBackend&&) = delete;
    auto operator=(ComputeBackend&&) -> ComputeBackend& = delete;
    virtual ~ComputeBackend() = default;

    [[nodiscard]] virtual auto getBuffer() const -> panda::Buffer = 0;
    virtual void update(float deltaSeconds) = 0;
};

[[nodiscard]] auto parseBackendKind(std::string_view name) -> BackendKind;
[[nodiscard]] auto createBackend(panda::Engine& engine, BackendKind kind) -> std::unique_ptr<ComputeBackend>;
[[nodiscard]] auto createVulkanBackend(const panda::Engine& engine) -> std::unique_ptr<ComputeBackend>;
[[nodiscard]] auto createCudaBackend(panda::Engine& engine) -> std::unique_ptr<ComputeBackend>;
}
