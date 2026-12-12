#pragma once

#include <glm/ext/vector_uint2.hpp>
#include <panda/Engine.hpp>
#include <panda/rendering/RenderView.hpp>
#include <panda/rendering/ShaderProgram.hpp>
#include <panda/resources/Buffer.hpp>

namespace demo::compute
{
struct Scene
{
    panda::ShaderProgram program;
};

[[nodiscard]] auto createScene(const panda::Engine& engine) -> Scene;
void uploadInitialParticles(const panda::Engine& engine, const panda::Buffer& buffer);
[[nodiscard]] auto createView(const Scene& scene, const panda::Buffer& buffer, glm::uvec2 extent) -> panda::RenderView;
void updateCamera(panda::RenderView& view, glm::uvec2 extent);
}
