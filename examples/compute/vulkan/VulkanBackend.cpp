#include "VulkanBackend.hpp"

#include <cstddef>
#include <demo/compute/ShaderResources.hpp>
#include <memory>
#include <panda/Engine.hpp>
#include <panda/compute/ComputeManager.hpp>
#include <panda/compute/ComputeProgram.hpp>
#include <panda/compute/ComputeResources.hpp>
#include <panda/diagnostics/Assert.hpp>
#include <panda/resources/Buffer.hpp>
#include <span>
#include <tuple>
#include <utility>
#include <vector>

#include "../ParticleData.hpp"
#include "ComputeBackend.hpp"

namespace demo::compute
{
VulkanBackend::VulkanBackend(const panda::compute::ComputeManager& manager,
                             panda::compute::ComputeProgram program,
                             panda::resources::Buffer buffer,
                             panda::compute::ComputeResources resources)
    : _manager {manager},
      _program {std::move(program)},
      _buffer {std::move(buffer)},
      _resources {std::move(resources)}
{
}

auto VulkanBackend::getBuffer() const -> panda::resources::Buffer
{
    return _buffer;
}

void VulkanBackend::update(float deltaSeconds)
{
    if (deltaSeconds == 0.0F)
    {
        return;
    }
    constexpr auto workgroupCount = (particleCount + particleWorkgroupSize - 1U) / particleWorkgroupSize;
    auto batch = panda::expect(_manager.createBatch(_program, _resources), "Create Vulkan compute batch");
    const auto constants = std::as_bytes(std::span {&deltaSeconds, std::size_t {1}});
    panda::expect(batch.setPushConstants(constants), "Set Vulkan compute push constants");
    panda::expect(batch.dispatch(workgroupCount, 1, 1), "Record Vulkan compute dispatch");
    const auto completion = panda::expect(batch.submit(), "Submit Vulkan compute update");
    std::ignore = completion;
}

auto createVulkanBackend(const panda::Engine& engine) -> std::unique_ptr<ComputeBackend>
{
    const auto shader = panda::expect(demo::compute::findShader("vulkan/advance.comp"), "Find compute shader");
    auto program = panda::expect(engine.getResourceManager().createComputeProgram({
                                     .compute = {.words = shader.words, .label = shader.key}
    }),
                                 "Create compute program");
    auto buffer = panda::expect(
        engine.getResourceManager().createBuffer(
            {.sizeBytes = sizeof(ParticleData) * particleCount,
             .usage = panda::resources::BufferUsage::Storage | panda::resources::BufferUsage::TransferDestination}),
        "Create compute storage buffer");
    auto resources = panda::compute::ComputeResources {std::vector {
        panda::compute::ComputeBufferBinding {.name = "particleBuffer",
                                              .range = {.buffer = buffer, .sizeBytes = buffer.getSizeBytes()}}}};
    return std::make_unique<VulkanBackend>(engine.getComputeManager(),
                                           std::move(program),
                                           std::move(buffer),
                                           std::move(resources));
}
}
