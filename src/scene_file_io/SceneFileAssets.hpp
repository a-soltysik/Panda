#pragma once

#include <filesystem>
#include <panda/base/Error.hpp>
#include <panda/scene/Scene.hpp>
#include <string>
#include <string_view>

namespace panda
{
class Engine;
}

namespace panda::scene::detail
{
[[nodiscard]] auto encodeSceneFile(const Scene& scene, const std::filesystem::path& path) -> Result<std::string>;
[[nodiscard]] auto decodeSceneFile(const Engine& engine, const std::filesystem::path& path, std::string_view json)
    -> Result<Scene>;
}
