#pragma once

#include <glm/ext/vector_uint2.hpp>
#include <panda/Engine.hpp>
#include <panda/rendering/GraphicsProgram.hpp>
#include <panda/rendering/RenderView.hpp>
#include <panda/resources/Buffer.hpp>

namespace demo::compute
{
[[nodiscard]] auto createParticleProgram(const panda::Engine& engine) -> panda::rendering::GraphicsProgram;
void uploadInitialParticles(const panda::Engine& engine, const panda::resources::Buffer& buffer);
[[nodiscard]] auto createView(const panda::rendering::GraphicsProgram& program,
                              const panda::resources::Buffer& buffer,
                              glm::uvec2 extent) -> panda::rendering::RenderView;
void updateView(panda::rendering::RenderView& view, const panda::resources::Buffer& buffer, glm::uvec2 extent);
}
