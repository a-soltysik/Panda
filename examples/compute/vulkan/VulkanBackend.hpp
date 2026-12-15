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
    VulkanBackend(const panda::ComputeManager& manager,
                  panda::ComputeProgram program,
                  panda::Buffer buffer,
                  panda::ComputeResources resources);

    [[nodiscard]] auto getBuffer() const -> panda::Buffer override;
    void update(float deltaSeconds) override;

private:
    const panda::ComputeManager& _manager;
    panda::ComputeProgram _program;
    panda::Buffer _buffer;
    panda::ComputeResources _resources;
};
}
