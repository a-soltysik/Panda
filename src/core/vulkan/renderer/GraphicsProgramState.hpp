#pragma once

#include <cstdint>
#include <memory>
#include <optional>
#include <panda/rendering/GraphicsProgram.hpp>
#include <string>
#include <variant>
#include <vector>

#include "renderer/ShaderReflection.hpp"

namespace panda::core::vulkan::renderer
{
struct OwnedShaderCode
{
    std::vector<std::uint32_t> words;
    std::string label;
};

struct ProgramVariant
{
    OwnedShaderCode vertex;
    std::optional<OwnedShaderCode> fragment;
    ShaderProgramLayout layout;
};

using ShadowVariant = std::variant<panda::rendering::ShaderShadowMode, ProgramVariant>;

}

namespace panda::rendering::detail
{
[[nodiscard]] auto sameShaderProgramInterface(const panda::core::vulkan::renderer::ProgramVariant& firstCamera,
                                              const panda::core::vulkan::renderer::ShadowVariant& firstShadow,
                                              const panda::core::vulkan::renderer::ProgramVariant& secondCamera,
                                              const panda::core::vulkan::renderer::ShadowVariant& secondShadow) -> bool;
}

namespace panda
{
struct panda::rendering::GraphicsProgram::State
{
    std::uint64_t revision {};
    const vk::raii::Device* device {};
    panda::rendering::ShaderVertexInput vertexInput {panda::rendering::ShaderVertexInput::StandardMesh};
    core::vulkan::renderer::ProgramVariant camera;
    core::vulkan::renderer::ShadowVariant shadow;
};

struct panda::rendering::GraphicsProgram::Identity
{
    std::shared_ptr<const State> current;
};
}
