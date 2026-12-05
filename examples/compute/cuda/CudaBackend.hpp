#pragma once

#include <panda/cuda/SharedCudaBuffer.hpp>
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
    CudaBackend(panda::Engine& engine, panda::cuda::SharedCudaBuffer buffer);

    [[nodiscard]] auto getBuffer() const -> panda::Buffer override;
    void update(float deltaSeconds) override;

private:
    panda::Engine& _engine;
    panda::cuda::SharedCudaBuffer _buffer;
};
}
