#include <assimp/mesh.h>
#include <assimp/vector3.h>

#include <cstdint>
#include <glm/ext/vector_float3.hpp>
#include <glm/geometric.hpp>
#include <limits>
#include <panda/geometry/Geometry.hpp>
#include <span>
#include <stdexcept>
#include <vector>

#include "AssimpScene.hpp"

namespace panda::import::detail
{
namespace
{
auto toVector(const aiVector3D& value) -> glm::vec3
{
    return {value.x, value.y, value.z};
}

auto makeVertex(const aiMesh& mesh, unsigned int index) -> panda::geometry::MeshVertex
{
    const auto positions = std::span {mesh.mVertices, mesh.mNumVertices};
    const auto normals = std::span {mesh.mNormals, mesh.mNumVertices};
    auto vertex =
        panda::geometry::MeshVertex {.position = toVector(positions[index]), .normal = toVector(normals[index])};
    if (mesh.HasTextureCoords(0))
    {
        const auto coordinates = std::span {mesh.mTextureCoords[0], mesh.mNumVertices};
        vertex.uv = {coordinates[index].x, coordinates[index].y};
    }
    if (mesh.HasVertexColors(0))
    {
        const auto colors = std::span {mesh.mColors[0], mesh.mNumVertices};
        const auto& color = colors[index];
        vertex.color = {color.r, color.g, color.b, color.a};
    }
    if (mesh.HasTangentsAndBitangents())
    {
        const auto tangents = std::span {mesh.mTangents, mesh.mNumVertices};
        const auto bitangents = std::span {mesh.mBitangents, mesh.mNumVertices};
        const auto tangent = toVector(tangents[index]);
        const auto sign = glm::dot(glm::cross(vertex.normal, tangent), toVector(bitangents[index])) < 0.0F;
        vertex.tangent = {tangent, sign ? -1.0F : 1.0F};
    }
    return vertex;
}

void appendTriangleIndices(const aiMesh& mesh, std::vector<std::uint32_t>& indices)
{
    const auto faces = std::span {mesh.mFaces, mesh.mNumFaces};
    indices.reserve(faces.size() * 3U);
    for (const auto& face : faces)
    {
        if (face.mNumIndices != 3U)
        {
            throw std::invalid_argument {"Mesh contains nontriangle primitives"};
        }
        const auto triangle = std::span {face.mIndices, face.mNumIndices};
        indices.insert(indices.end(), triangle.begin(), triangle.end());
    }
}

}

auto convertGeometry(const aiMesh& mesh) -> panda::geometry::Geometry
{
    if (!mesh.HasPositions() || !mesh.HasNormals() || mesh.mNumFaces == 0 ||
        mesh.mNumFaces > std::numeric_limits<std::uint32_t>::max() / 3U)
    {
        throw std::invalid_argument {"Expected a static triangle mesh with normals"};
    }
    auto geometry = panda::geometry::Geometry {};
    auto& indices = geometry.indices.emplace<std::vector<std::uint32_t>>();
    geometry.vertices.reserve(mesh.mNumVertices);
    for (auto index = 0U; index < mesh.mNumVertices; ++index)
    {
        geometry.vertices.push_back(makeVertex(mesh, index));
    }
    appendTriangleIndices(mesh, indices);
    return geometry;
}

}
