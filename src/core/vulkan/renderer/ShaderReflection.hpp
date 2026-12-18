#pragma once

#include <cstdint>
#include <optional>
#include <panda/base/Error.hpp>
#include <panda/rendering/GraphicsProgram.hpp>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace panda::core::vulkan::renderer
{
enum class ShaderStage : std::uint8_t
{
    Vertex,
    Fragment,
    Compute
};

enum class ShaderDescriptorKind : std::uint8_t
{
    UniformBuffer,
    StorageBuffer,
    CombinedImageSampler,
    Other
};

// NOLINTBEGIN(misc-no-recursion) This models a finite reflected block tree by value.
struct ShaderBlockType
{
    std::uint32_t flags {};
    std::uint32_t scalarWidth {};
    std::uint32_t scalarSignedness {};
    std::uint32_t vectorComponents {};
    std::uint32_t matrixColumns {};
    std::uint32_t matrixRows {};
    std::uint32_t matrixStride {};
    bool rowMajor {};
    std::vector<std::uint32_t> arrayDimensions;
    friend auto operator==(const ShaderBlockType&, const ShaderBlockType&) -> bool = default;
};

struct ShaderBlockMember
{
    std::string name;
    std::uint32_t offset {};
    std::uint32_t size {};
    std::uint32_t arrayStride {};
    std::vector<ShaderBlockMember> members;
    ShaderBlockType type {};
    friend auto operator==(const ShaderBlockMember&, const ShaderBlockMember&) -> bool = default;
};
// NOLINTEND(misc-no-recursion)

enum class ShaderInterfaceFormat : std::uint8_t
{
    Float,
    SignedInteger,
    UnsignedInteger,
    Float2,
    Float3,
    Float4
};

struct ShaderInterfaceVariable
{
    std::string name;
    std::uint32_t location {};
    ShaderInterfaceFormat format {ShaderInterfaceFormat::Float};
    std::uint32_t matrixColumns {1};
    friend auto operator==(const ShaderInterfaceVariable&, const ShaderInterfaceVariable&) -> bool = default;
};

struct ShaderSpecializationConstant
{
    std::string name;
    std::uint32_t id {};
    friend auto operator==(const ShaderSpecializationConstant&, const ShaderSpecializationConstant&) -> bool = default;
};

enum class ShaderImageDimension : std::uint8_t
{
    TwoDimensional,
    ThreeDimensional,
    Cube
};

struct ShaderSampledImage
{
    ShaderImageDimension dimension {ShaderImageDimension::TwoDimensional};
    ShaderInterfaceFormat sampleType {ShaderInterfaceFormat::Float};
    // OpTypeImage Depth is 0 for non-depth, 1 for depth, and 2 if unspecified.
    std::uint32_t depth {};
    bool arrayed {};
    bool multisampled {};
    friend auto operator==(const ShaderSampledImage&, const ShaderSampledImage&) -> bool = default;
};

struct ShaderDescriptor
{
    std::string name;
    std::uint32_t set {};
    std::uint32_t binding {};
    std::uint32_t count {};
    ShaderDescriptorKind kind {ShaderDescriptorKind::Other};
    std::vector<std::uint32_t> arrayDimensions;
    std::uint32_t blockSize {};
    std::vector<ShaderBlockMember> members;
    std::optional<ShaderSampledImage> sampledImage;
};

struct ShaderPushConstantBlock
{
    std::uint32_t offset {};
    std::uint32_t size {};
    std::vector<ShaderBlockMember> members;
};

struct ShaderReflection
{
    ShaderStage stage {ShaderStage::Vertex};
    std::vector<ShaderDescriptor> descriptors;
    std::vector<ShaderPushConstantBlock> pushConstantBlocks;
    std::vector<ShaderInterfaceVariable> inputs;
    std::vector<ShaderInterfaceVariable> outputs;
    std::vector<ShaderSpecializationConstant> specializationConstants;
};

struct ShaderProgramDescriptor
{
    std::uint32_t set {};
    std::uint32_t binding {};
    std::uint32_t count {};
    ShaderDescriptorKind kind {ShaderDescriptorKind::Other};

    struct StageLayout
    {
        ShaderStage stage {ShaderStage::Vertex};
        std::uint32_t blockSize {};
        std::vector<ShaderBlockMember> members;
    };

    std::vector<StageLayout> stageLayouts;
    std::vector<std::string> names;
    std::optional<ShaderSampledImage> sampledImage;
};

struct ShaderProgramPushConstantBlock
{
    ShaderPushConstantBlock block;
    std::vector<ShaderStage> stages;
};

struct ShaderProgramSpecializationConstant
{
    std::string name;
    std::uint32_t id {};
    ShaderStage stage {ShaderStage::Vertex};
    friend auto operator==(const ShaderProgramSpecializationConstant&, const ShaderProgramSpecializationConstant&)
        -> bool = default;
};

struct ShaderProgramLayout
{
    std::vector<ShaderProgramDescriptor> descriptors;
    std::vector<ShaderProgramPushConstantBlock> pushConstantBlocks;
    std::vector<ShaderInterfaceVariable> vertexInputs;
    std::vector<ShaderProgramSpecializationConstant> specializationConstants;
};

[[nodiscard]] auto reflectShader(std::span<const std::uint32_t> words,
                                 ShaderStage expectedStage,
                                 std::string_view diagnosticLabel) -> Result<ShaderReflection>;
[[nodiscard]] auto reflectGraphicsProgram(std::span<const std::uint32_t> vertexWords,
                                          std::optional<std::span<const std::uint32_t>> fragmentWords,
                                          std::string_view diagnosticLabel) -> Result<ShaderProgramLayout>;
[[nodiscard]] auto buildShaderProgramLayout(std::span<const ShaderReflection> shaders, std::string_view diagnosticLabel)
    -> Result<ShaderProgramLayout>;
[[nodiscard]] auto specializationConstantId(const ShaderProgramLayout& program,
                                            ShaderStage stage,
                                            std::string_view name,
                                            std::string_view diagnosticLabel) -> Result<std::uint32_t>;
[[nodiscard]] auto validateShaderBlockMembers(std::span<const ShaderBlockMember> shaderMembers,
                                              std::span<const ShaderBlockMember> hostMembers,
                                              std::string_view diagnosticLabel,
                                              bool requireComplete = false) -> Result<void>;
[[nodiscard]] auto validateShaderProgramDescriptors(const ShaderProgramLayout& program,
                                                    std::span<const ShaderDescriptor> expectedDescriptors,
                                                    std::string_view diagnosticLabel) -> Result<void>;
}
