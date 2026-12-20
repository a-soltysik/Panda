#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <panda/Error.hpp>
#include <panda/compute/ComputeManager.hpp>
#include <panda/compute/ComputeResources.hpp>
#include <panda/submission/CompletionPoint.hpp>
#include <span>
#include <variant>
#include <vector>

#include "vulkan/compute/ComputeProgramState.hpp"

namespace panda::core::vulkan::resources
{
class MemoryPool;
}

namespace panda::detail
{
class BufferResource;
class ComputeCommand;

class ComputeBatchImpl final
{
public:
    ComputeBatchImpl(const compute::ComputeManager& manager,
                     std::shared_ptr<const ComputeProgramState> program,
                     compute::ComputeResources resources,
                     std::array<std::uint32_t, 3> maximumGroupCounts);
    ~ComputeBatchImpl();
    ComputeBatchImpl(const ComputeBatchImpl&) = delete;
    auto operator=(const ComputeBatchImpl&) -> ComputeBatchImpl& = delete;
    ComputeBatchImpl(ComputeBatchImpl&&) = delete;
    auto operator=(ComputeBatchImpl&&) -> ComputeBatchImpl& = delete;

    [[nodiscard]] auto setPushConstants(std::span<const std::byte> bytes) -> Result<void>;
    [[nodiscard]] auto dispatch(std::uint32_t x, std::uint32_t y, std::uint32_t z) -> Result<void>;
    [[nodiscard]] auto submit() const -> Result<submission::CompletionPoint>;

private:
    friend class compute::ComputeManager;

    [[nodiscard]] auto validateResources(const vk::raii::Device& device,
                                         const core::vulkan::resources::MemoryPool& pool) const
        -> Result<std::vector<std::shared_ptr<BufferResource>>>;
    [[nodiscard]] auto recordNativeCommands(ComputeCommand& command) const -> Result<void>;

    struct PushConstants
    {
        std::vector<std::byte> bytes;
    };

    struct Dispatch
    {
        std::array<std::uint32_t, 3> groupCounts;
    };

    [[nodiscard]] static auto recordOperation(ComputeCommand& command, const PushConstants& operation) -> Result<void>;
    [[nodiscard]] static auto recordOperation(ComputeCommand& command, const Dispatch& operation) -> Result<void>;

    using Operation = std::variant<PushConstants, Dispatch>;

    const compute::ComputeManager& _manager;
    std::shared_ptr<const ComputeProgramState> _program;
    compute::ComputeResources _resources;
    std::array<std::uint32_t, 3> _maximumGroupCounts;
    std::vector<Operation> _operations;
    bool _hasDispatch {false};
    bool _pushConstantsSet {false};
};
}
