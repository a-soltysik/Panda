#pragma once

#include <filesystem>
#include <optional>
#include <panda/Engine.hpp>
#include <panda/base/Error.hpp>
#include <panda/scene/Scene.hpp>

#include "ApplicationOptions.hpp"

namespace panda::application
{
/// Creates the loaded scene or the default still-life scene for Scene Studio.
[[nodiscard]] auto createApplicationScene(const Engine& engine,
                                          const ApplicationOptions& options,
                                          const std::filesystem::path& assetRoot) -> Result<scene::Scene>;

/// Applies the example's studio environment after the initial scene has been loaded.
void applyStudioEnvironment(const Engine& engine, const std::filesystem::path& assetRoot, scene::Scene& scene);
}
