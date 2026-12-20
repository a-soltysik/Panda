#pragma once

#include <array>
#include <cstdint>
#include <panda/rendering/RenderView.hpp>
#include <string_view>

namespace panda::core::vulkan::renderer
{
struct MaterialTextureSlot
{
    std::string_view shaderName;
    panda::resources::Texture panda::rendering::Material::* texture;
};

inline constexpr auto materialTextureSlots = std::array {
    MaterialTextureSlot {.shaderName = "baseColorMap",         .texture = &panda::rendering::Material::baseColorTexture},
    MaterialTextureSlot {.shaderName = "metallicRoughnessMap",
                         .texture = &panda::rendering::Material::metallicRoughnessTexture                              },
    MaterialTextureSlot {.shaderName = "emissiveMap",          .texture = &panda::rendering::Material::emissiveTexture },
    MaterialTextureSlot {.shaderName = "normalMap",            .texture = &panda::rendering::Material::normalTexture   },
    MaterialTextureSlot {.shaderName = "occlusionMap",         .texture = &panda::rendering::Material::occlusionTexture}
};
}
