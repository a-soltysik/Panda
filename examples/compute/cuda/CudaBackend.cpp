#include "CudaBackend.hpp"

#include <driver_types.h>

#include <cstddef>
#include <cstdint>
#include <expected>
#include <memory>
#include <panda/Engine.hpp>
#include <panda/base/Error.hpp>
#include <panda/cuda/Cuda.hpp>
#include <panda/cuda/CudaSession.hpp>
#include <panda/cuda/SharedCudaBuffer.hpp>
#include <panda/diagnostics/Assert.hpp>
#include <panda/interop/ExternalBuffer.hpp>
#include <panda/resources/Buffer.hpp>
#include <string>
#include <utility>

#include "ComputeBackend.hpp"
#include "ComputeCudaBoundary.hpp"
#include "ParticleData.hpp"

namespace demo::compute
{
CudaBackend::CudaBackend(panda::Engine& engine, panda::cuda::SharedCudaBuffer buffer)
    : _engine {engine},
      _buffer {std::move(buffer)}
{
}

auto CudaBackend::getBuffer() const -> panda::Buffer
{
    return _buffer.getBuffer();
}

void CudaBackend::update(float deltaSeconds)
{
    if (deltaSeconds == 0.0F)
    {
        return;
    }
    const auto buffer = _buffer.getBuffer();
    auto& externalBuffers = _engine.getExternalBufferManager();
    auto released = panda::expect(externalBuffers.releaseToExternal(buffer), "Release buffer to CUDA");
    const auto submitted = panda::expect(
        _buffer.submitWork(
            released,
            [deltaSeconds](cudaStream_t stream, std::byte* pointer, std::uint64_t size) -> panda::Result<void> {
                const auto status = enqueueParticleUpdate(stream, pointer, size, deltaSeconds);
                if (status != 0)
                {
                    return std::unexpected {
                        panda::makeError(panda::ErrorCode::BackendFailure,
                                         "CUDA instance update failed with status " + std::to_string(status))};
                }
                return {};
            }),
        "Submit CUDA update");
    [[maybe_unused]] const auto acquired =
        panda::expect(externalBuffers.acquireFromExternal(released), "Reacquire buffer for Vulkan");
    panda::expect(submitted.workResult, "Queue CUDA instance update");
}

auto createCudaBackend(panda::Engine& engine) -> std::unique_ptr<ComputeBackend>
{
    const auto availability = panda::expect(panda::cuda::queryAvailability(), "Query CUDA availability");
    panda::expect(availability == panda::cuda::Availability::Available, "CUDA runtime is unavailable");
    auto session = panda::expect(panda::cuda::CudaSession::create(engine.getDeviceInfo().deviceUuid),
                                 "Create matching CUDA session");
    auto external = panda::expect(engine.getExternalBufferManager().createBuffer(
                                      {.sizeBytes = sizeof(ParticleData) * particleCount,
                                       .usage = panda::BufferUsage::Storage | panda::BufferUsage::TransferDestination}),
                                  "Create shared instance buffer");
    panda::expect(external.hasSemaphore(), "CUDA compute needs an exported timeline semaphore");
    auto imported = panda::expect(session.importBuffer(std::move(external)), "Import instance buffer into CUDA");
    auto backend = std::make_unique<CudaBackend>(engine, std::move(imported));
    return std::unique_ptr<ComputeBackend> {std::move(backend)};
}

auto cudaBackendAvailable() noexcept -> bool
{
    return true;
}
}
