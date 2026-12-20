#include <stb_easy_font.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <glm/ext/matrix_float4x4.hpp>
#include <glm/ext/vector_float2.hpp>
#include <glm/ext/vector_float3.hpp>
#include <glm/ext/vector_float4.hpp>
#include <glm/geometric.hpp>
#include <glm/matrix.hpp>
#include <limits>
#include <numbers>
#include <optional>
#include <panda/Engine.hpp>
#include <panda/Error.hpp>
#include <panda/geometry/Geometry.hpp>
#include <panda/rendering/RenderView.hpp>
#include <panda/resources/Mesh.hpp>
#include <panda/resources/ResourceManager.hpp>
#include <panda/submission/SubmissionManager.hpp>
#include <panda/submission/UploadBatch.hpp>
#include <panda/tools/debug/Draw.hpp>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace panda::tools::debug
{
using panda::geometry::Geometry;
using panda::rendering::AlphaMode;
using panda::rendering::Material;
using panda::rendering::MaterialModel;
using panda::rendering::MeshDraw;
using panda::rendering::RenderCamera;
using panda::rendering::RenderFace;
using panda::rendering::RenderView;
using panda::resources::Mesh;
using panda::resources::ResourceManager;
using panda::submission::UploadBatch;

namespace
{
constexpr auto lineWidthMeters = 0.008F;
constexpr auto minimumLineLengthSquared = 1.0e-12F;
constexpr auto minimumBasisLengthSquared = 1.0e-10F;
constexpr auto minimumHomogeneousW = 1.0e-6F;
constexpr auto minimumVectorLength = 1.0e-6F;
constexpr auto vectorHeadRatio = 0.2F;
constexpr auto vectorHeadMaxLengthMeters = 0.2F;
constexpr auto sphereSegments = std::size_t {32};
constexpr auto fontHeightPixels = 12.0F;
constexpr auto fontQuadsPerCharacter = std::size_t {32};
constexpr auto verticesPerQuad = std::size_t {4};
constexpr auto tau = 2.0F * std::numbers::pi_v<float>;

using Quad = std::array<glm::vec3, verticesPerQuad>;

struct DebugLine
{
    glm::vec3 start;
    glm::vec3 end;
    glm::vec4 color;
    float width {lineWidthMeters};
};

struct VectorArrowHead
{
    glm::vec3 tip;
    glm::vec3 base;
    glm::vec3 side;
    float length;
};

struct EasyFontVertex
{
    float x;
    float y;
    float z;
    std::array<std::uint8_t, 4> color;
};

struct LabelPlacement
{
    glm::vec3 origin;
    glm::vec3 right;
    glm::vec3 up;
    float scale;
};

auto isFinite(float value) -> bool
{
    return std::isfinite(value);
}

auto isFinite(glm::vec3 value) -> bool
{
    return isFinite(value.x) && isFinite(value.y) && isFinite(value.z);
}

auto isFinite(glm::vec4 value) -> bool
{
    return isFinite(value.x) && isFinite(value.y) && isFinite(value.z) && isFinite(value.w);
}

auto unprojectPoint(const glm::mat4& inverseViewProjection, glm::vec2 ndc) -> Result<glm::vec3>
{
    const auto homogeneous = inverseViewProjection * glm::vec4 {ndc, 0.5F, 1.0F};
    if (!isFinite(homogeneous) || std::abs(homogeneous.w) < minimumHomogeneousW)
    {
        return std::unexpected {makeError(ErrorCode::InvalidArgument, "Debug drawing camera projection is invalid")};
    }
    return glm::vec3 {homogeneous} / homogeneous.w;
}

void addVertex(panda::geometry::Geometry& geometry, glm::vec3 position, glm::vec4 color)
{
    geometry.vertices.push_back({.position = position, .normal = {}, .color = color});
}

void addQuad(panda::geometry::Geometry& geometry, const Quad& quad, glm::vec4 color)
{
    addVertex(geometry, quad[0], color);
    addVertex(geometry, quad[1], color);
    addVertex(geometry, quad[2], color);
    addVertex(geometry, quad[0], color);
    addVertex(geometry, quad[2], color);
    addVertex(geometry, quad[3], color);
}

template <typename Camera>
void addLine(panda::geometry::Geometry& geometry, const DebugLine& line, const Camera& camera)
{
    const auto direction = line.end - line.start;
    if (glm::dot(direction, direction) < minimumLineLengthSquared)
    {
        return;
    }
    const auto viewDirection = camera.position - (line.start + line.end) * 0.5F;
    auto side = glm::cross(direction, viewDirection);
    if (glm::dot(side, side) < minimumBasisLengthSquared)
    {
        side = glm::cross(direction, camera.up);
    }
    if (glm::dot(side, side) < minimumBasisLengthSquared)
    {
        side = camera.right;
    }
    const auto offset = glm::normalize(side) * (line.width * 0.5F);
    addQuad(geometry,
            Quad {line.start - offset, line.start + offset, line.end + offset, line.end - offset},
            line.color);
}

template <typename Command, typename Camera>
void appendVectorArrowHead(panda::geometry::Geometry& geometry,
                           const Command& command,
                           const VectorArrowHead& head,
                           const Camera& camera)
{
    const auto halfHeadLength = head.length * 0.5F;
    addLine(geometry,
            DebugLine {.start = head.tip,
                       .end = head.base + head.side * halfHeadLength,
                       .color = command.color,
                       .width = command.lineThicknessMeters},
            camera);
    addLine(geometry,
            DebugLine {.start = head.tip,
                       .end = head.base - head.side * halfHeadLength,
                       .color = command.color,
                       .width = command.lineThicknessMeters},
            camera);
}

auto isPrintableAscii(std::string_view text) -> bool
{
    return std::ranges::all_of(text, [](char character) {
        const auto value = static_cast<unsigned char>(character);
        return value == '\n' || (value >= 32U && value <= 126U);
    });
}

auto createLabelVertices(std::string_view text) -> Result<std::vector<EasyFontVertex>>
{
    if (!isPrintableAscii(text))
    {
        return std::unexpected {makeError(ErrorCode::InvalidArgument, "Spatial debug labels support printable ASCII")};
    }
    static_assert(sizeof(EasyFontVertex) == 16);
    const auto maximumBytesPerCharacter = fontQuadsPerCharacter * verticesPerQuad * sizeof(EasyFontVertex);
    if (text.size() > static_cast<std::size_t>(std::numeric_limits<int>::max()) / maximumBytesPerCharacter)
    {
        return std::unexpected {makeError(ErrorCode::ResourceExhausted, "Spatial debug label is too long")};
    }
    auto writableText = std::string {text};
    const auto maximumVertices = text.size() * fontQuadsPerCharacter * verticesPerQuad;
    auto vertices = std::vector<EasyFontVertex>(maximumVertices);
    const auto quadCount = stb_easy_font_print(0.0F,
                                               0.0F,
                                               writableText.data(),
                                               nullptr,
                                               vertices.data(),
                                               static_cast<int>(maximumVertices * sizeof(EasyFontVertex)));
    vertices.resize(static_cast<std::size_t>(quadCount) * verticesPerQuad);
    return vertices;
}

auto labelVertexPosition(const EasyFontVertex& vertex, const LabelPlacement& placement) -> glm::vec3
{
    return placement.origin + (placement.right * (vertex.x * placement.scale)) -
           (placement.up * (vertex.y * placement.scale));
}

auto makeLabelQuad(const std::vector<EasyFontVertex>& vertices, std::size_t offset, const LabelPlacement& placement)
    -> Quad
{
    return {labelVertexPosition(vertices.at(offset), placement),
            labelVertexPosition(vertices.at(offset + 1U), placement),
            labelVertexPosition(vertices.at(offset + 2U), placement),
            labelVertexPosition(vertices.at(offset + 3U), placement)};
}

template <typename Command>
auto isValidCommand(const Command& command, bool needsSize, bool needsLineThickness) -> bool
{
    return isFinite(command.start) && isFinite(command.end) && isFinite(command.color) && isFinite(command.size) &&
           (!needsSize || command.size > 0.0F) &&
           (!needsLineThickness || (isFinite(command.lineThicknessMeters) && command.lineThicknessMeters > 0.0F));
}

auto makeMeshDraw(panda::resources::Mesh mesh, bool depthTest) -> panda::rendering::MeshDraw
{
    auto material = panda::rendering::Material {};
    material.model = panda::rendering::MaterialModel::Unlit;
    material.alphaMode = panda::rendering::AlphaMode::Blend;
    material.renderFace = panda::rendering::RenderFace::Both;
    return panda::rendering::MeshDraw {.mesh = std::move(mesh),
                                       .material = std::move(material),
                                       .shaderResources = std::nullopt,
                                       .depthTest = depthTest};
}

struct UploadContext
{
    const panda::resources::ResourceManager& resources;
    panda::submission::UploadBatch& batch;
    std::vector<panda::rendering::MeshDraw> draws;
};

auto addGeometryToBatch(UploadContext& upload, const panda::geometry::Geometry& geometry, bool depthTest)
    -> Result<void>
{
    if (geometry.vertices.empty())
    {
        return {};
    }
    auto mesh = upload.resources.createMeshForGeometry(geometry);
    if (!mesh)
    {
        return std::unexpected {mesh.error()};
    }
    if (const auto written = upload.batch.write(*mesh, geometry); !written)
    {
        return std::unexpected {written.error()};
    }
    upload.draws.push_back(makeMeshDraw(std::move(*mesh), depthTest));
    return {};
}

auto createPendingDraws(const panda::resources::ResourceManager& resources,
                        panda::submission::UploadBatch& batch,
                        const panda::geometry::Geometry& tested,
                        const panda::geometry::Geometry& overlay) -> Result<std::vector<panda::rendering::MeshDraw>>
{
    auto upload = UploadContext {.resources = resources, .batch = batch, .draws = {}};
    if (const auto added = addGeometryToBatch(upload, tested, true); !added)
    {
        return std::unexpected {added.error()};
    }
    if (const auto added = addGeometryToBatch(upload, overlay, false); !added)
    {
        return std::unexpected {added.error()};
    }
    return std::move(upload.draws);
}

auto submitAndAppend(panda::submission::UploadBatch& batch,
                     std::vector<panda::rendering::MeshDraw> draws,
                     panda::rendering::RenderView& view) -> Result<void>
{
    if (draws.empty())
    {
        return {};
    }
    view.meshes.reserve(view.meshes.size() + draws.size());
    if (const auto submitted = batch.submit(); !submitted)
    {
        return std::unexpected {submitted.error()};
    }
    for (auto& draw : draws)
    {
        view.meshes.push_back(std::move(draw));
    }
    return {};
}
}

auto Draw::makeCameraBasis(const panda::rendering::RenderCamera& camera) -> Result<CameraBasis>
{
    if (!isFinite(camera.position))
    {
        return std::unexpected {makeError(ErrorCode::InvalidArgument, "Debug drawing needs a finite camera position")};
    }
    const auto determinant = glm::determinant(camera.viewProjection);
    if (!isFinite(determinant) || std::abs(determinant) < minimumHomogeneousW)
    {
        return std::unexpected {
            makeError(ErrorCode::InvalidArgument, "Debug drawing needs an invertible camera matrix")};
    }
    const auto inverse = glm::inverse(camera.viewProjection);
    const auto center = unprojectPoint(inverse, {0.0F, 0.0F});
    const auto rightPoint = unprojectPoint(inverse, {0.01F, 0.0F});
    const auto downPoint = unprojectPoint(inverse, {0.0F, 0.01F});
    if (!center || !rightPoint || !downPoint)
    {
        return std::unexpected {makeError(ErrorCode::InvalidArgument, "Debug drawing camera projection is invalid")};
    }
    auto right = *rightPoint - *center;
    auto up = *center - *downPoint;
    if (glm::dot(right, right) < minimumBasisLengthSquared || glm::dot(up, up) < minimumBasisLengthSquared)
    {
        return std::unexpected {makeError(ErrorCode::InvalidArgument, "Debug drawing camera basis is degenerate")};
    }
    return CameraBasis {.right = glm::normalize(right), .up = glm::normalize(up), .position = camera.position};
}

void Draw::line(glm::vec3 start, glm::vec3 end, LineStyle style)
{
    _commands.push_back({.kind = Kind::Line,
                         .start = start,
                         .end = end,
                         .color = style.color,
                         .lineThicknessMeters = style.thicknessMeters,
                         .depthTest = style.depthTest,
                         .text = {}});
}

void Draw::arrow(glm::vec3 start, glm::vec3 direction, LineStyle style)
{
    _commands.push_back({.kind = Kind::Arrow,
                         .start = start,
                         .end = direction,
                         .color = style.color,
                         .lineThicknessMeters = style.thicknessMeters,
                         .depthTest = style.depthTest,
                         .text = {}});
}

void Draw::point(glm::vec3 position, PointStyle style)
{
    _commands.push_back({.kind = Kind::Point,
                         .start = position,
                         .color = style.color,
                         .size = style.sizeMeters,
                         .depthTest = style.depthTest,
                         .text = {}});
}

void Draw::wireSphere(glm::vec3 center, float radiusMeters, LineStyle style)
{
    _commands.push_back({.kind = Kind::Sphere,
                         .start = center,
                         .color = style.color,
                         .size = radiusMeters,
                         .lineThicknessMeters = style.thicknessMeters,
                         .depthTest = style.depthTest,
                         .text = {}});
}

void Draw::label(glm::vec3 topLeft, std::string_view text, LabelStyle style)
{
    _commands.push_back({.kind = Kind::Label,
                         .start = topLeft,
                         .color = style.color,
                         .size = style.heightMeters,
                         .depthTest = style.depthTest,
                         .text = std::string {text}});
}

void Draw::appendLineGeometry(panda::geometry::Geometry& geometry, const Command& command, const CameraBasis& camera)
{
    addLine(geometry,
            DebugLine {.start = command.start,
                       .end = command.end,
                       .color = command.color,
                       .width = command.lineThicknessMeters},
            camera);
}

void Draw::appendArrowGeometry(panda::geometry::Geometry& geometry, const Command& command, const CameraBasis& camera)
{
    const auto length = glm::length(command.end);
    if (length <= minimumVectorLength)
    {
        return;
    }
    const auto direction = command.end / length;
    const auto tip = command.start + command.end;
    auto side = glm::cross(direction, camera.position - tip);
    if (glm::dot(side, side) < minimumBasisLengthSquared)
    {
        side = camera.right;
    }
    side = glm::normalize(side);
    const auto headLength = std::min(length * vectorHeadRatio, vectorHeadMaxLengthMeters);
    const auto headBase = tip - direction * headLength;
    addLine(
        geometry,
        DebugLine {.start = command.start, .end = tip, .color = command.color, .width = command.lineThicknessMeters},
        camera);
    appendVectorArrowHead(geometry,
                          command,
                          VectorArrowHead {.tip = tip, .base = headBase, .side = side, .length = headLength},
                          camera);
}

void Draw::appendPointGeometry(panda::geometry::Geometry& geometry, const Command& command, const CameraBasis& camera)
{
    const auto half = command.size * 0.5F;
    addLine(geometry,
            DebugLine {.start = command.start - camera.right * half,
                       .end = command.start + camera.right * half,
                       .color = command.color},
            camera);
    addLine(geometry,
            DebugLine {.start = command.start - camera.up * half,
                       .end = command.start + camera.up * half,
                       .color = command.color},
            camera);
}

void Draw::appendSphereGeometry(panda::geometry::Geometry& geometry, const Command& command, const CameraBasis& camera)
{
    static constexpr auto axes = std::array {
        std::pair {glm::vec3 {1.0F, 0.0F, 0.0F}, glm::vec3 {0.0F, 1.0F, 0.0F}},
        std::pair {glm::vec3 {1.0F, 0.0F, 0.0F}, glm::vec3 {0.0F, 0.0F, 1.0F}},
        std::pair {glm::vec3 {0.0F, 1.0F, 0.0F}, glm::vec3 {0.0F, 0.0F, 1.0F}}
    };
    for (const auto& [axisU, axisV] : axes)
    {
        auto previous = command.start + axisU * command.size;
        for (auto segment = std::size_t {1}; segment <= sphereSegments; ++segment)
        {
            const auto angle = tau * static_cast<float>(segment) / static_cast<float>(sphereSegments);
            const auto next = command.start + command.size * (std::cos(angle) * axisU + std::sin(angle) * axisV);
            addLine(geometry,
                    DebugLine {.start = previous,
                               .end = next,
                               .color = command.color,
                               .width = command.lineThicknessMeters},
                    camera);
            previous = next;
        }
    }
}

auto Draw::appendLabelGeometry(panda::geometry::Geometry& geometry, const Command& command, const CameraBasis& camera)
    -> Result<void>
{
    if (command.text.empty())
    {
        return {};
    }
    auto vertices = createLabelVertices(command.text);
    if (!vertices)
    {
        return std::unexpected {vertices.error()};
    }
    const auto placement = LabelPlacement {.origin = command.start,
                                           .right = camera.right,
                                           .up = camera.up,
                                           .scale = command.size / fontHeightPixels};
    for (auto offset = std::size_t {}; offset < vertices->size(); offset += verticesPerQuad)
    {
        addQuad(geometry, makeLabelQuad(*vertices, offset, placement), command.color);
    }
    return {};
}

auto Draw::appendCommand(panda::geometry::Geometry& geometry, const Command& command, const CameraBasis& camera)
    -> Result<void>
{
    switch (command.kind)
    {
    case Kind::Line:
        appendLineGeometry(geometry, command, camera);
        return {};
    case Kind::Arrow:
        appendArrowGeometry(geometry, command, camera);
        return {};
    case Kind::Point:
        appendPointGeometry(geometry, command, camera);
        return {};
    case Kind::Sphere:
        appendSphereGeometry(geometry, command, camera);
        return {};
    case Kind::Label:
        return appendLabelGeometry(geometry, command, camera);
    }
    return std::unexpected {makeError(ErrorCode::InvalidArgument, "Unknown debug drawing command")};
}

auto Draw::appendCommands(const std::vector<Command>& commands,
                          const CameraBasis& camera,
                          panda::geometry::Geometry& tested,
                          panda::geometry::Geometry& overlay) -> Result<void>
{
    for (const auto& command : commands)
    {
        const auto needsSize =
            command.kind == Kind::Point || command.kind == Kind::Sphere || command.kind == Kind::Label;
        const auto needsLineThickness =
            command.kind == Kind::Line || command.kind == Kind::Arrow || command.kind == Kind::Sphere;
        if (!isValidCommand(command, needsSize, needsLineThickness))
        {
            return std::unexpected {makeError(ErrorCode::InvalidArgument, "Debug drawing received invalid geometry")};
        }
        auto& geometry = command.depthTest ? tested : overlay;
        if (const auto appended = appendCommand(geometry, command, camera); !appended)
        {
            return appended;
        }
    }
    return {};
}

auto Draw::buildGeometry(const std::vector<Command>& commands,
                         const panda::rendering::RenderCamera& camera,
                         panda::geometry::Geometry& tested,
                         panda::geometry::Geometry& overlay) -> Result<void>
{
    const auto cameraBasis = makeCameraBasis(camera);
    if (!cameraBasis)
    {
        return std::unexpected {cameraBasis.error()};
    }
    return appendCommands(commands, *cameraBasis, tested, overlay);
}

auto Draw::appendTo(const Engine& engine, panda::rendering::RenderView& view) const -> Result<void>
{
    const auto& resources = engine.getResourceManager();
    const auto& submissions = engine.getSubmissionManager();
    if (_commands.empty())
    {
        return {};
    }
    auto tested = panda::geometry::Geometry {};
    auto overlay = panda::geometry::Geometry {};
    if (const auto built = buildGeometry(_commands, view.camera, tested, overlay); !built)
    {
        return built;
    }
    auto batch = submissions.createUploadBatch();
    auto draws = createPendingDraws(resources, batch, tested, overlay);
    if (!draws)
    {
        return std::unexpected {draws.error()};
    }
    return submitAndAppend(batch, std::move(*draws), view);
}

void Draw::clear() noexcept
{
    _commands.clear();
}

auto Draw::isEmpty() const noexcept -> bool
{
    return _commands.empty();
}
}
