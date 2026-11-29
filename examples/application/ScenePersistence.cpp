#include "ScenePersistence.hpp"

#include <expected>
#include <filesystem>
#include <fstream>
#include <ios>
#include <iterator>
#include <panda/base/Error.hpp>
#include <panda/scene/Scene.hpp>
#include <string>
#include <system_error>
#include <utility>

#include "AssetSources.hpp"
#include "SceneJson.hpp"

namespace panda::application
{
namespace
{
auto writeFile(const std::filesystem::path& path, const std::string& text) -> bool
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

auto replaceDocumentFile(const std::filesystem::path& path, const std::string& text) -> Result<void>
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

auto readApplicationDocument(const std::filesystem::path& path) -> Result<ApplicationDocument>
{
    auto file = std::ifstream {path, std::ios::binary};
    if (!file)
    {
        return std::unexpected {makeError(ErrorCode::InvalidArgument, "Could not open scene document")};
    }
    auto contents = std::string {std::istreambuf_iterator<char> {file}, std::istreambuf_iterator<char> {}};
    if (file.bad())
    {
        return std::unexpected {makeError(ErrorCode::BackendFailure, "Could not read scene document")};
    }
    return decodeApplicationDocument(contents);
}

auto writeSceneDocument(const std::filesystem::path& path, const scene::Scene& scene) -> Result<void>
{
    auto snapshot = scene.exportDocument();
    if (!snapshot)
    {
        return std::unexpected {snapshot.error()};
    }
    auto sources = describeAssets(snapshot->assets);
    if (!sources)
    {
        return std::unexpected {sources.error()};
    }
    auto encoded = encodeApplicationDocument({.scene = std::move(snapshot->document), .assets = std::move(*sources)});
    if (!encoded)
    {
        return std::unexpected {encoded.error()};
    }

    return replaceDocumentFile(path, *encoded);
}
}
