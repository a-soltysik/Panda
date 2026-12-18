#pragma once

#include <glm/ext/vector_uint2.hpp>
#include <panda/Engine.hpp>
#include <panda/rendering/GraphicsProgram.hpp>
#include <panda/rendering/RenderView.hpp>
#include <panda/resources/Buffer.hpp>

namespace demo::compute
{
[[nodiscard]] auto createParticleProgram(const panda::Engine& engine) -> panda::GraphicsProgram;
void uploadInitialParticles(const panda::Engine& engine, const panda::Buffer& buffer);
[[nodiscard]] auto createView(const panda::GraphicsProgram& program, const panda::Buffer& buffer, glm::uvec2 extent)
    -> panda::RenderView;
void updateView(panda::RenderView& view, const panda::Buffer& buffer, glm::uvec2 extent);
}
