#pragma once

#include <panda/cuda/SharedBuffer.hpp>
#include <panda/resources/Buffer.hpp>

#include "ComputeBackend.hpp"

namespace panda
{
class Engine;
}

namespace demo::compute
{
class CudaBackend final : public ComputeBackend
{
public:
    CudaBackend(panda::Engine& engine, panda::cuda::SharedBuffer buffer);

    [[nodiscard]] auto getBuffer() const -> panda::resources::Buffer override;
    void update(float deltaSeconds) override;

private:
    panda::Engine& _engine;
    panda::cuda::SharedBuffer _buffer;
};
}
