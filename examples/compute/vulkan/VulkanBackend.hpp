#pragma once

#include <panda/compute/ComputeManager.hpp>
#include <panda/compute/ComputeProgram.hpp>
#include <panda/compute/ComputeResources.hpp>
#include <panda/resources/Buffer.hpp>

#include "ComputeBackend.hpp"

namespace panda
{
class Engine;
}

namespace demo::compute
{
class VulkanBackend final : public ComputeBackend
{
public:
    VulkanBackend(const panda::compute::ComputeManager& manager,
                  panda::compute::ComputeProgram program,
                  panda::resources::Buffer buffer,
                  panda::compute::ComputeResources resources);

    [[nodiscard]] auto getBuffer() const -> panda::resources::Buffer override;
    void update(float deltaSeconds) override;

private:
    const panda::compute::ComputeManager& _manager;
    panda::compute::ComputeProgram _program;
    panda::resources::Buffer _buffer;
    panda::compute::ComputeResources _resources;
};
}
