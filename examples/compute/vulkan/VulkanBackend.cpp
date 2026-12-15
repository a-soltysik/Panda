#include "VulkanBackend.hpp"

#include <cstddef>
#include <demo/compute/ShaderResources.hpp>
#include <memory>
#include <panda/Engine.hpp>
#include <panda/compute/ComputeManager.hpp>
#include <panda/compute/ComputeProgram.hpp>
#include <panda/compute/ComputeResources.hpp>
#include <panda/diagnostics/Assert.hpp>
#include <panda/rendering/ShaderProgram.hpp>
#include <panda/resources/Buffer.hpp>
#include <span>
#include <tuple>
#include <utility>
#include <vector>

#include "../ParticleData.hpp"
#include "ComputeBackend.hpp"

namespace demo::compute
{
VulkanBackend::VulkanBackend(const panda::ComputeManager& manager,
                             panda::ComputeProgram program,
                             panda::Buffer buffer,
                             panda::ComputeResources resources)
    : _manager {manager},
      _program {std::move(program)},
      _buffer {std::move(buffer)},
      _resources {std::move(resources)}
{
}

auto VulkanBackend::getBuffer() const -> panda::Buffer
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
    const auto completion = panda::expect(
        _manager.submitWork(_program,
                            _resources,
                            [deltaSeconds, workgroupCount](auto& encoder) {
                                const auto constants = std::as_bytes(std::span {&deltaSeconds, std::size_t {1}});
                                if (const auto pushed = encoder.setPushConstants(constants); !pushed)
                                {
                                    return pushed;
                                }
                                return encoder.dispatch(workgroupCount, 1, 1);
                            }),
        "Submit Vulkan compute update");
    std::ignore = completion;
}

auto createVulkanBackend(const panda::Engine& engine) -> std::unique_ptr<ComputeBackend>
{
    const auto shader = panda::expect(demo::compute::findShader("vulkan/advance.comp"), "Find compute shader");
    auto program =
        panda::expect(engine.getResourceManager().createComputeProgram(
                          {.words = shader.words, .stage = panda::ShaderStage::Compute, .label = shader.key}),
                      "Create compute program");
    auto buffer = panda::expect(engine.getResourceManager().createBuffer(
                                    {.size = sizeof(ParticleData) * particleCount,
                                     .usage = panda::BufferUsage::Storage | panda::BufferUsage::TransferDestination}),
                                "Create compute storage buffer");
    auto resources = panda::ComputeResources {std::vector {
        panda::ComputeBufferBinding {.name = "particleBuffer", .buffer = buffer, .size = buffer.getSize()}}};
    return std::make_unique<VulkanBackend>(engine.getComputeManager(),
                                           std::move(program),
                                           std::move(buffer),
                                           std::move(resources));
}
}
