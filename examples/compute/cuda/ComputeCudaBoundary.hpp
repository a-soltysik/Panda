#pragma once

#include <driver_types.h>

#include <cstddef>
#include <cstdint>

[[nodiscard]] auto enqueueParticleUpdate(cudaStream_t stream,
                                         std::byte* deviceBuffer,
                                         std::uint64_t size,
                                         float deltaSeconds) noexcept -> std::int32_t;
