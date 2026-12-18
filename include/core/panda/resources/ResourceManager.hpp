#pragma once

/// @file
/// Engine-owned creation of ordinary GPU resources.

#include <panda/base/Error.hpp>
#include <panda/compute/ComputeProgram.hpp>
#include <panda/rendering/GraphicsProgram.hpp>
#include <panda/resources/Buffer.hpp>
#include <panda/resources/Mesh.hpp>
#include <panda/resources/OffscreenTarget.hpp>
#include <panda/resources/Texture.hpp>

namespace vk::raii
{
class Device;
}

namespace panda
{
class Engine;
struct Geometry;

namespace core::vulkan::resources
{
class MemoryPool;
}

namespace core::vulkan::upload
{
class UploadManager;
}

/// @brief Creates resources that belong to one Engine.
/// This facade is borrowed from Engine and must not outlive it. Calls are serialized
/// with other operations on the owning Engine.
class ResourceManager final
{
public:
    ResourceManager(const ResourceManager&) = delete;
    auto operator=(const ResourceManager&) -> ResourceManager& = delete;
    ResourceManager(ResourceManager&&) = delete;
    auto operator=(ResourceManager&&) -> ResourceManager& = delete;
    ~ResourceManager() = default;

    /// @brief Creates an ordinary fixed-size buffer with undefined initial bytes.
    /// @return A shared resource owner or a validation/allocation/backend error.
    /// May allocate; submits no work and does not wait.
    [[nodiscard]] auto createBuffer(const BufferDesc& description) const -> Result<Buffer>;

    /// @brief Creates an optimal-tiled 2D image or cubemap with undefined initial contents.
    /// @return A shared image owner or a validation/allocation/backend error.
    /// May allocate; submits no work and does not wait.
    [[nodiscard]] auto createTexture(const TextureDesc& description) const -> Result<Texture>;

    /// @brief Creates a single-sample RGBA8 sRGB color target for offscreen rendering.
    /// @return A target or an InvalidArgument/Unsupported/allocation error.
    [[nodiscard]] auto createOffscreenTarget(const OffscreenTargetDesc& description) const -> Result<OffscreenTarget>;

    /// @brief Creates fixed vertex storage and optional index storage for one mesh.
    /// @return A shared mesh owner or a validation/allocation/backend error.
    /// May allocate; submits no work and does not wait.
    [[nodiscard]] auto createMesh(const MeshDesc& description) const -> Result<Mesh>;

    /// @brief Creates storage matching standard CPU geometry without uploading it.
    /// @return A shared mesh owner or a validation/allocation/backend error.
    /// Empty indices create a non-indexed mesh.
    [[nodiscard]] auto createMeshForGeometry(const Geometry& geometry) const -> Result<Mesh>;

    /// @brief Validates and copies the camera and optional shadow stages into an Engine-bound program.
    /// Stage slots determine the expected SPIR-V stages, which reflection verifies.
    /// @return A shared graphics program owner or an error that identifies the incompatible stage or binding.
    /// May allocate host memory. Submits no work and creates no Vulkan pipelines.
    [[nodiscard]] auto createGraphicsProgram(const GraphicsProgramDesc& description) const -> Result<GraphicsProgram>;

    /// @brief Creates an immutable compute pipeline from the compute module in its description.
    /// The program accepts reflected storage-buffer descriptors in set zero and
    /// an optional push-constant block at offset zero.
    /// @return An Engine-bound owner or a validation/backend error. Submits no work.
    [[nodiscard]] auto createComputeProgram(const ComputeProgramDesc& description) const -> Result<ComputeProgram>;

    /// @brief Replaces a program's shared revision when the reflected camera and shadow ABI is unchanged.
    /// Copies of the handle observe the new revision; renderers lazily prepare matching pipelines before recording.
    /// A validation or interface error leaves the current revision unchanged. Call at an update boundary while
    /// Engine operations are serialized.
    [[nodiscard]] auto reloadGraphicsProgram(const GraphicsProgram& program,
                                             const GraphicsProgramDesc& description) const -> Result<void>;

private:
    friend class Engine;

    explicit ResourceManager(const vk::raii::Device& device,
                             core::vulkan::resources::MemoryPool& pool,
                             core::vulkan::upload::UploadManager& uploads) noexcept;

    const vk::raii::Device& _device;
    core::vulkan::resources::MemoryPool& _pool;
    core::vulkan::upload::UploadManager& _uploads;
};
}
