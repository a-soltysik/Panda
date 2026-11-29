#pragma once

#include <filesystem>
#include <panda/base/Error.hpp>
#include <panda/scene/Scene.hpp>

#include "SceneJson.hpp"

namespace panda::application
{
[[nodiscard]] auto readApplicationDocument(const std::filesystem::path& path) -> Result<ApplicationDocument>;
[[nodiscard]] auto writeSceneDocument(const std::filesystem::path& path, const scene::Scene& scene) -> Result<void>;
}
