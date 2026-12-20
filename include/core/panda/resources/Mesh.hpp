#pragma once

/// @file
/// Shared ownership of vertex and optional index buffers.

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <panda/geometry/VertexLayout.hpp>
#include <span>
#include <vector>

namespace panda::resources
{
class Mesh;
}

namespace std
{
template <>
struct hash<panda::resources::Mesh>;
}

namespace panda::detail
{
class MeshResource;
}

namespace panda::geometry
{
struct VertexAttribute;
}

namespace panda::resources
{
class ResourceManager;

/// @brief Integer width used by a mesh's indices.
enum class MeshIndexType : std::uint8_t
{
    UInt16,
    UInt32
};

/// @brief Index count and element type for an indexed mesh.
struct MeshIndexDesc
{
    /// Number of indices; must be nonzero when an index description is present.
    std::uint32_t count;
    /// Width of each index element.
    MeshIndexType type {MeshIndexType::UInt16};
};

/// @brief Fixed vertex and optional index storage for one mesh.
struct MeshDesc
{
    /// Number of vertices; must be nonzero.
    std::uint32_t vertexCount;
    /// Number of bytes between the starts of consecutive vertices; must be nonzero.
    std::uint32_t vertexStrideBytes;
    /// Index storage; absence creates a non-indexed mesh.
    std::optional<MeshIndexDesc> indices {};
    /// Optional attributes in each vertex. An empty list creates upload-only storage.
    /// When present, Position is required and semantic/format pairs must match the standard shader meaning.
    std::vector<geometry::VertexAttribute> attributes {};
};

/// @brief Copyable owner of a mesh's vertex and optional index storage.
/// Engine outlives every copy. Copies retain the same mesh and do not synchronize
/// GPU access; no work is submitted by this handle. Vulkan buffers remain private.
class Mesh final
{
public:
    /// @brief Creates an empty handle.
    Mesh();
    /// @brief Retains the same mesh without copying its data.
    Mesh(const Mesh& other);
    /// @brief Releases the previous mesh and retains other's mesh.
    auto operator=(const Mesh& other) -> Mesh&;
    /// @brief Transfers ownership and leaves other empty.
    Mesh(Mesh&& other) noexcept;
    /// @brief Releases the previous mesh and transfers ownership.
    auto operator=(Mesh&& other) noexcept -> Mesh&;
    /// @brief Releases one owner; the last owner destroys its buffers and allocations.
    ~Mesh();
    /// @brief Reports whether this handle retains a mesh.
    [[nodiscard]] auto isValid() const noexcept -> bool;

    /// @brief Process-local resource ID shared by copies of this handle. Empty handles return zero.
    [[nodiscard]] auto getId() const noexcept -> std::uint64_t;
    /// @brief Compares whether two handles retain the same mesh resource.
    [[nodiscard]] auto operator==(const Mesh& other) const noexcept -> bool;
    /// @brief Returns the vertex count, or zero for an empty handle.
    [[nodiscard]] auto getVertexCount() const noexcept -> std::uint32_t;
    /// @brief Returns the vertex stride in bytes, or zero for an empty handle.
    [[nodiscard]] auto getVertexStrideBytes() const noexcept -> std::uint32_t;
    /// @brief Returns a view of this mesh's declared attributes, or an empty view for an upload-only/invalid mesh.
    /// The view remains valid while any copy of this mesh retains its resource.
    [[nodiscard]] auto getVertexAttributes() const noexcept -> std::span<const geometry::VertexAttribute>;
    /// @brief Returns the vertex storage size in bytes, or zero for an empty handle.
    [[nodiscard]] auto getVertexSizeBytes() const noexcept -> std::uint64_t;
    /// @brief Returns the index count, or zero for an empty or non-indexed mesh.
    [[nodiscard]] auto getIndexCount() const noexcept -> std::uint32_t;
    /// @brief Returns the index type, or absence for an empty or non-indexed mesh.
    [[nodiscard]] auto getIndexType() const noexcept -> std::optional<MeshIndexType>;
    /// @brief Returns index storage size in bytes, or zero for an empty or non-indexed mesh.
    [[nodiscard]] auto getIndexSizeBytes() const noexcept -> std::uint64_t;

private:
    friend class ResourceManager;
    friend class panda::detail::MeshResource;
    friend struct std::hash<panda::resources::Mesh>;
    explicit Mesh(std::shared_ptr<panda::detail::MeshResource> resource);
    std::shared_ptr<panda::detail::MeshResource> _resource;
    std::uint64_t _id {0};
};
}

namespace std
{
template <>
/// @brief Hashes Mesh handles for unordered containers.
struct hash<panda::resources::Mesh>
{
    /// @brief Computes a hash consistent with Mesh equality.
    /// @param mesh Mesh handle to hash.
    /// @return Hash value for the handle's resource identity.
    [[nodiscard]] auto operator()(const panda::resources::Mesh& mesh) const noexcept -> std::size_t;
};
}
