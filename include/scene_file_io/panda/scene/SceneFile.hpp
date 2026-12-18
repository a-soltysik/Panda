#pragma once

/// @file
/// Portable Panda scene files.

#include <filesystem>
#include <panda/base/Error.hpp>
#include <panda/scene/Scene.hpp>

namespace panda
{
class Engine;
}

namespace panda::scene
{
/// @brief Saves an editable scene as a versioned UTF-8 JSON file.
/// @param scene Scene whose object IDs, hierarchy, components and material edits are saved.
/// @param path Destination file. Referenced asset files must be beneath its directory.
/// @return Success, or an error identifying an unsupported scene element, an asset
/// with no supported source, or a file operation that failed. Failure preserves an
/// existing destination.
/// The file records the source path and selector of each imported resource. Referenced files stay external and use
/// paths relative to the scene file. Serialize this call with changes to the scene.
[[nodiscard]] auto saveScene(const Scene& scene, const std::filesystem::path& path) -> Result<void>;

/// @brief Reads a Panda scene file and recreates its referenced resources.
/// @param engine Engine used to create resources. It must outlive the returned Scene
/// and any copies of its resource handles.
/// @param path Scene file. Asset paths resolve beneath its directory.
/// @return A newly reconstructed Scene with preserved identities and edits, or an
/// error identifying the invalid document or the resource that could not be restored.
/// This call can block while reading files and uploading resources; success returns
/// only after those resources are ready. Serialize it with other Engine operations.
/// The caller may replace its current scene after a successful return.
[[nodiscard]] auto loadScene(const Engine& engine, const std::filesystem::path& path) -> Result<Scene>;
}
