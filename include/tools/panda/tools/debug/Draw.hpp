#pragma once

/// @file
/// Small, scene-independent spatial debug drawing helpers.

#include <cstdint>
#include <glm/vec3.hpp>
#include <glm/vec4.hpp>
#include <panda/Error.hpp>
#include <panda/rendering/RenderView.hpp>
#include <string>
#include <string_view>
#include <vector>

namespace panda
{
class Engine;
}

namespace panda::geometry
{
struct Geometry;
}

namespace panda::tools::debug
{
/// @brief Color, world-space thickness and depth behavior for line-based debug shapes.
struct LineStyle
{
    /// RGBA vertex color used by the unlit line geometry.
    glm::vec4 color {1.0F};
    /// Full line thickness in world-space meters; must be finite and positive.
    float thicknessMeters {0.008F};
    /// Whether scene depth can hide the line geometry.
    bool depthTest {true};
};

/// @brief Color, size and depth behavior for a point marker.
struct PointStyle
{
    /// RGBA vertex color used by the unlit point geometry.
    glm::vec4 color {1.0F};
    /// Full marker width and height in world-space meters; must be finite and positive.
    float sizeMeters {0.06F};
    /// Whether scene depth can hide the marker.
    bool depthTest {true};
};

/// @brief Appearance and occlusion settings for a spatial debug label.
struct LabelStyle
{
    /// RGBA vertex color used by the unlit label geometry.
    glm::vec4 color {1.0F};
    /// Requested label height in world-space meters.
    float heightMeters {0.12F};
    /// Whether scene depth can hide the label.
    bool depthTest {true};
};

/// @brief Collects world-space helpers and appends them as transient draws to a RenderView.
/// Primitive input is validated together by appendTo(); individual primitive calls do not report errors.
/// The class does not own or inspect a Scene.
class Draw final
{
public:
    /// @brief Adds a line segment between two world-space positions.
    /// @param start World-space start position.
    /// @param end World-space end position.
    /// @param style Color, thickness and depth-test settings.
    void line(glm::vec3 start, glm::vec3 end, LineStyle style = {});

    /// @brief Adds an arrow from a world-space position along a direction vector.
    /// @param start World-space arrow origin.
    /// @param direction World-space displacement from the origin to the arrow tip.
    /// @param style Color, thickness and depth-test settings.
    void arrow(glm::vec3 start, glm::vec3 direction, LineStyle style = {});

    /// @brief Adds a camera-facing cross marker at a world-space position.
    /// @param position World-space marker center.
    /// @param style Color, marker size and depth-test settings.
    void point(glm::vec3 position, PointStyle style = {});

    /// @brief Adds a wire sphere made from three perpendicular great circles.
    /// @param center World-space sphere center.
    /// @param radiusMeters Sphere radius in world-space meters; must be finite and positive.
    /// @param style Color, line thickness and depth-test settings.
    void wireSphere(glm::vec3 center, float radiusMeters, LineStyle style = {});

    /// @brief Adds a camera-facing world-space label.
    /// @param topLeft World-space position of the label's top-left corner.
    /// @param text Printable ASCII text; copied into this Draw object.
    /// @param style Color, world-space height and depth-test settings.
    /// @note Non-printable ASCII text is reported by appendTo(); this call only queues a copy.
    void label(glm::vec3 topLeft, std::string_view text, LabelStyle style = {});

    /// @brief Uploads generated meshes and appends them as unlit, shadowless draws to the view.
    /// @param engine Engine that owns generated resources and accepts their upload.
    /// @param view Render view that receives the generated draws; the Engine must own all of its existing handles.
    /// @return Success or invalid camera/primitive data, allocation, upload or submission error. Failure leaves the
    /// existing draw contents intact and keeps the queued primitives available for clearing or rebuilding.
    [[nodiscard]] auto appendTo(const Engine& engine, rendering::RenderView& view) const -> Result<void>;

    /// @brief Removes all queued debug primitives.
    void clear() noexcept;

    /// @brief Reports whether this object has no queued primitives.
    /// @return True when no primitive commands are queued.
    [[nodiscard]] auto isEmpty() const noexcept -> bool;

private:
    struct CameraBasis
    {
        glm::vec3 right;
        glm::vec3 up;
        glm::vec3 position;
    };

    enum class Kind : std::uint8_t
    {
        Line,
        Arrow,
        Point,
        Sphere,
        Label
    };

    struct Command
    {
        Kind kind;
        glm::vec3 start;
        glm::vec3 end {};
        glm::vec4 color {1.0F};
        float size {};
        float lineThicknessMeters {LineStyle {}.thicknessMeters};
        bool depthTest {true};
        std::string text;
    };

    [[nodiscard]] static auto makeCameraBasis(const rendering::RenderCamera& camera) -> Result<CameraBasis>;
    [[nodiscard]] static auto buildGeometry(const std::vector<Command>& commands,
                                            const rendering::RenderCamera& camera,
                                            geometry::Geometry& tested,
                                            geometry::Geometry& overlay) -> Result<void>;
    [[nodiscard]] static auto appendCommands(const std::vector<Command>& commands,
                                             const CameraBasis& camera,
                                             geometry::Geometry& tested,
                                             geometry::Geometry& overlay) -> Result<void>;
    [[nodiscard]] static auto appendCommand(geometry::Geometry& geometry,
                                            const Command& command,
                                            const CameraBasis& camera) -> Result<void>;
    static void appendLineGeometry(geometry::Geometry& geometry, const Command& command, const CameraBasis& camera);
    static void appendArrowGeometry(geometry::Geometry& geometry, const Command& command, const CameraBasis& camera);
    static void appendPointGeometry(geometry::Geometry& geometry, const Command& command, const CameraBasis& camera);
    static void appendSphereGeometry(geometry::Geometry& geometry, const Command& command, const CameraBasis& camera);
    [[nodiscard]] static auto appendLabelGeometry(geometry::Geometry& geometry,
                                                  const Command& command,
                                                  const CameraBasis& camera) -> Result<void>;

    std::vector<Command> _commands;
};
}
