#include <cstddef>
#include <expected>
#include <filesystem>
#include <fstream>
#include <ios>
#include <panda/Engine.hpp>
#include <panda/Error.hpp>
#include <panda/scene/Scene.hpp>
#include <panda/scene/io/SceneFile.hpp>
#include <string>
#include <string_view>
#include <system_error>

#include "SceneFileAssets.hpp"

namespace panda::scene::io
{
namespace
{
auto writeFile(const std::filesystem::path& path, std::string_view text) -> bool
{
    auto file = std::ofstream {path, std::ios::binary};
    file.write(text.data(), static_cast<std::streamsize>(text.size()));
    file.close();
    return static_cast<bool>(file);
}

void removeTemporaryDocument(const std::filesystem::path& directory, const std::filesystem::path& file)
{
    auto error = std::error_code {};
    std::filesystem::remove(file, error);
    std::filesystem::remove(directory, error);
}

auto replaceDocumentFile(const std::filesystem::path& path, std::string_view text) -> Result<void>
{
    auto temporaryDirectory = path;
    temporaryDirectory += ".tmp";
    auto error = std::error_code {};
    if (!std::filesystem::create_directory(temporaryDirectory, error))
    {
        return std::unexpected {makeError(ErrorCode::BackendFailure, "Could not reserve temporary scene directory")};
    }

    const auto temporary = temporaryDirectory / "document.json";
    const auto written = writeFile(temporary, text);
    if (written)
    {
        std::filesystem::rename(temporary, path, error);
    }
    removeTemporaryDocument(temporaryDirectory, temporary);
    if (!written)
    {
        return std::unexpected {makeError(ErrorCode::BackendFailure, "Could not write temporary scene document")};
    }
    if (error)
    {
        return std::unexpected {
            makeError(ErrorCode::BackendFailure, "Could not replace scene document: " + error.message())};
    }
    return {};
}
}

namespace
{
auto readSceneFile(const std::filesystem::path& path) -> Result<std::string>
{
    auto error = std::error_code {};
    if (!std::filesystem::is_regular_file(path, error))
    {
        return std::unexpected {makeError(ErrorCode::InvalidArgument, "Expected a regular scene file")};
    }
    auto file = std::ifstream {path, std::ios::binary};
    file.seekg(0, std::ios::end);
    const auto size = file.tellg();
    if (size < 0)
    {
        return std::unexpected {makeError(ErrorCode::BackendFailure, "Could not open scene document")};
    }
    auto contents = std::string(static_cast<std::size_t>(size), '\0');
    file.seekg(0);
    if (!file.read(contents.data(), static_cast<std::streamsize>(contents.size())))
    {
        return std::unexpected {makeError(ErrorCode::BackendFailure, "Could not read scene document")};
    }
    return contents;
}

}

auto saveScene(const Scene& scene, const std::filesystem::path& path) -> Result<void>
{
    return panda::scene::detail::encodeSceneFile(scene, path).and_then([&](const auto& json) {
        return replaceDocumentFile(path, json);
    });
}

auto loadScene(const Engine& engine, const std::filesystem::path& path) -> Result<Scene>
{
    if (!engine.isValid())
    {
        return std::unexpected {makeError(ErrorCode::InvalidArgument, "Scene load requires a live Engine")};
    }
    return readSceneFile(path).and_then([&](const auto& json) {
        return panda::scene::detail::decodeSceneFile(engine, path, json);
    });
}
}
