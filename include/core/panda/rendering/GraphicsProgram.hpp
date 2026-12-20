#pragma once

/// @file
/// Engine-bound ownership of a validated graphics shader program.

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <panda/Error.hpp>
#include <panda/shaders/ShaderCode.hpp>
#include <variant>

namespace vk::raii
{
class Device;
}

namespace panda::rendering
{
class GraphicsProgram;
}

namespace std
{
template <>
struct hash<panda::rendering::GraphicsProgram>;
}

namespace panda::resources
{
class ResourceManager;
}

namespace panda::core::vulkan::renderer
{
class ApplicationShaderBindings;
class MeshPipelineCache;
}

namespace panda::rendering
{

/// @brief Vertex input contract for the camera and any explicit shadow stages.
enum class ShaderVertexInput : std::uint8_t
{
    StandardMesh,  ///< Vertex attributes are supplied by a Panda mesh.
    Procedural     ///< The vertex stage produces vertices without mesh attributes.
};

/// @brief Shadow selection when the application supplies no shadow code.
enum class ShaderShadowMode : std::uint8_t
{
    None,         ///< The program has no shadow variant.
    StandardMesh  ///< The built-in, undeformed mesh shadow variant is suitable.
};

/// @brief Application stages used when rendering the program into shadow maps.
struct ShaderShadowStages
{
    shaders::ShaderCode vertex;                      ///< Required shadow vertex stage.
    std::optional<shaders::ShaderCode> fragment {};  ///< Optional depth/discard stage.
};

/// @brief Stages and draw contracts for one graphics program.
struct GraphicsProgramDesc
{
    shaders::ShaderCode vertex;    ///< Camera vertex stage.
    shaders::ShaderCode fragment;  ///< Camera fragment stage.
    ShaderVertexInput vertexInput {
        ShaderVertexInput::StandardMesh};                       ///< Contract shared by camera and shadow variants.
    std::variant<ShaderShadowMode, ShaderShadowStages> shadow;  ///< Choose built-in, explicit or no shadows.
};

/// @brief Copyable owner of a program identity. Engine outlives every copy.
class GraphicsProgram final
{
public:
    /// @brief Creates an empty handle.
    GraphicsProgram() = default;

    /// @brief Reports whether the handle owns a program.
    [[nodiscard]] auto isValid() const noexcept -> bool;

    /// @brief Process-local resource ID shared by copies of this handle. Empty handles return zero.
    [[nodiscard]] auto getId() const noexcept -> std::uint64_t;
    /// @brief Compares whether two handles retain the same program identity, including across reloads.
    [[nodiscard]] auto operator==(const GraphicsProgram& other) const noexcept -> bool;

private:
    friend class resources::ResourceManager;
    friend struct std::hash<panda::rendering::GraphicsProgram>;
    friend class panda::core::vulkan::renderer::MeshPipelineCache;
    friend class panda::core::vulkan::renderer::ApplicationShaderBindings;
    struct State;
    struct Identity;

    [[nodiscard]] static auto create(const vk::raii::Device& device, const GraphicsProgramDesc& description)
        -> Result<GraphicsProgram>;
    [[nodiscard]] auto snapshot() const -> std::shared_ptr<const State>;

    explicit GraphicsProgram(std::shared_ptr<const State> state);

    std::shared_ptr<Identity> _identity;
    std::uint64_t _id {0};
};
}

namespace std
{
template <>
/// @brief Hashes GraphicsProgram handles for unordered containers.
struct hash<panda::rendering::GraphicsProgram>
{
    /// @brief Computes a hash consistent with GraphicsProgram equality.
    /// @param program GraphicsProgram handle to hash.
    /// @return Hash value for the program identity.
    [[nodiscard]] auto operator()(const panda::rendering::GraphicsProgram& program) const noexcept -> std::size_t;
};
}
