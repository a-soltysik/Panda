#pragma once

/// @file
/// Editable scene state captured for application tools and custom writers.

#include <optional>
#include <panda/math/Transform.hpp>
#include <panda/rendering/RenderView.hpp>
#include <panda/resources/Texture.hpp>
#include <panda/scene/ObjectId.hpp>
#include <panda/scene/Scene.hpp>
#include <string>
#include <variant>
#include <vector>

namespace panda::scene
{
/// @brief A copy of the editable scene state. Editing the copy leaves the Scene untouched.
/// Resource handles retain the original resources. Their owning Engines must outlive the snapshot.
struct SceneSnapshot
{
    /// @brief A live object identified within the captured document.
    struct Object
    {
        /// Stable, document-local ID of this object.
        ObjectId id {0};
        /// Editable object name; names need not be unique.
        std::string name;
        /// Transform relative to parentId, or relative to the scene when parentId is empty.
        Transform localTransform {};
        /// Stable ID of the parent object, if any.
        std::optional<ObjectId> parentId;
        /// The object's own visibility flag. Child visibility is independent.
        bool visible {true};
        /// The material ID selects an entry in SceneSnapshot::materials.
        std::optional<MeshInstance> mesh;
        /// Perspective or orthographic camera attached to this object, if any.
        std::optional<std::variant<PerspectiveCamera, OrthographicCamera>> camera;
        /// Light attached to this object, if any.
        std::optional<Light> light;
    };

    /// @brief A registered material and its document-local ID.
    struct RegisteredMaterial
    {
        /// Stable, document-local ID used by mesh instances.
        MaterialId id {0};
        /// Material values and resource handles at snapshot time.
        Material material;
    };

    /// Stable identifier of the captured scene document.
    DocumentId documentId {0};
    /// Scene-wide render settings captured with the objects.
    SceneSettings settings;
    /// ID of the active camera object, if one is selected.
    std::optional<ObjectId> activeCameraId;
    /// Optional preprocessed image-based lighting used by the scene.
    std::optional<EnvironmentLighting> environment;
    /// Optional skybox texture used by the scene.
    std::optional<Texture> skybox;
    /// All registered materials, including the Studio material and unused entries.
    std::vector<RegisteredMaterial> materials;
    /// Scene objects in snapshot iteration order, with their components and parent links.
    std::vector<Object> objects;
};
}
