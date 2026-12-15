#include <cuda_runtime_api.h>
#include <driver_types.h>

#include <cstddef>
#include <cstdint>

#include "ComputeCudaBoundary.hpp"
#include "ParticleData.hpp"

using demo::compute::ParticleData;
using demo::compute::particleWorkgroupSize;

namespace
{
__global__ void advanceParticles(ParticleData* particles, std::uint32_t count, float deltaSeconds)
{
    static constexpr auto gravityAcceleration = 4.8F;
    const auto index = (blockIdx.x * blockDim.x) + threadIdx.x;
    if (index >= count)
    {
        return;
    }
    // The CUDA thread index selects one element from the flat device buffer.
    // NOLINTNEXTLINE(cppcoreguidelines-pro-bounds-pointer-arithmetic)
    auto& particle = particles[index];
    if (particle.velocityAndAge.w >= particle.initialVelocityAndLife.w)
    {
        static constexpr auto launchHeight = 0.15F;
        particle.positionAndSize = {0.0F, launchHeight, 0.0F, particle.positionAndSize.w};
        particle.velocityAndAge = {particle.initialVelocityAndLife.x,
                                   particle.initialVelocityAndLife.y,
                                   particle.initialVelocityAndLife.z,
                                   0.0F};
    }
    particle.positionAndSize.x += particle.velocityAndAge.x * deltaSeconds;
    particle.positionAndSize.y += particle.velocityAndAge.y * deltaSeconds;
    particle.positionAndSize.z += particle.velocityAndAge.z * deltaSeconds;
    particle.velocityAndAge.y -= gravityAcceleration * deltaSeconds;
    particle.velocityAndAge.w += deltaSeconds;
}
}

auto enqueueParticleUpdate(cudaStream_t stream,
                           std::byte* deviceBuffer,
                           std::uint64_t size,
                           float deltaSeconds) noexcept -> std::int32_t
{
    if (size == 0 || size % sizeof(ParticleData) != 0)
    {
        return cudaErrorInvalidValue;
    }
    const auto particleTotal = static_cast<std::uint32_t>(size / sizeof(ParticleData));
    const auto blockCount = (particleTotal + particleWorkgroupSize - 1U) / particleWorkgroupSize;
    auto* particles = reinterpret_cast<ParticleData*>(deviceBuffer);
    advanceParticles<<<blockCount, particleWorkgroupSize, 0, stream>>>(particles, particleTotal, deltaSeconds);
    return cudaGetLastError();
}
