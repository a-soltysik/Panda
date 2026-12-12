#include "AssetIo.hpp"

#include <algorithm>
#include <assimp/IOStream.hpp>
#include <expected>
#include <filesystem>
#include <optional>
#include <panda/base/Error.hpp>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>

namespace panda::import::detail
{
namespace
{
auto isWithinRoot(const std::filesystem::path& root, const std::filesystem::path& path) -> bool
{
    const auto relative = path.lexically_relative(root);
    return !relative.empty() && !relative.is_absolute() && *relative.begin() != "..";
}

auto canonicalPath(const std::filesystem::path& path, std::string_view description) -> Result<std::filesystem::path>
{
    auto error = std::error_code {};
    auto canonical = std::filesystem::canonical(path, error);
    if (error)
    {
        const auto invalid = error == std::errc::no_such_file_or_directory || error == std::errc::not_a_directory ||
                             error == std::errc::invalid_argument;
        return std::unexpected {makeError(invalid ? ErrorCode::InvalidArgument : ErrorCode::BackendFailure,
                                          std::string {description} + ": " + error.message(),
                                          NativeError {.api = error.category().name(), .code = error.value()})};
    }
    return canonical;
}
}

auto resolveAssetPaths(const std::filesystem::path& root, const std::filesystem::path& source)
    -> Result<ResolvedAssetPaths>
{
    if (root.empty() || source.empty() || source.is_absolute())
    {
        return std::unexpected {
            makeError(ErrorCode::InvalidArgument, "Asset root and relative source path are required")};
    }
    auto canonicalRoot = canonicalPath(root, "Could not resolve asset root");
    if (!canonicalRoot)
    {
        return std::unexpected {canonicalRoot.error()};
    }
    auto canonicalSource = canonicalPath(*canonicalRoot / source, "Could not resolve asset source");
    if (!canonicalSource)
    {
        return std::unexpected {canonicalSource.error()};
    }
    if (!std::filesystem::is_directory(*canonicalRoot) || !std::filesystem::is_regular_file(*canonicalSource) ||
        !isWithinRoot(*canonicalRoot, *canonicalSource))
    {
        return std::unexpected {
            makeError(ErrorCode::InvalidArgument, "Asset source must be a file beneath the asset root")};
    }
    return ResolvedAssetPaths {.root = *canonicalRoot,
                               .source = *canonicalSource,
                               .relativeSource = canonicalSource->lexically_relative(*canonicalRoot)};
}

auto toUtf8(const std::filesystem::path& path) -> std::string
{
    const auto value = path.generic_u8string();
    return {reinterpret_cast<const char*>(value.data()), value.size()};
}

AssetIo::AssetIo(std::filesystem::path root, const std::filesystem::path& source)
    : _root {std::move(root)},
      _sourceDirectory {source.parent_path()}
{
}

auto AssetIo::Exists(const char* path) const -> bool
{
    const auto resolved = resolve(path);
    return resolved && std::filesystem::is_regular_file(*resolved);
}

auto AssetIo::getOsSeparator() const -> char
{
    return '/';
}

auto AssetIo::Open(const char* path, const char* mode) -> Assimp::IOStream*
{
    if (mode == nullptr || (std::string_view {mode} != "rb" && std::string_view {mode} != "r"))
    {
        return nullptr;
    }
    const auto resolved = resolve(path);
    if (!resolved)
    {
        rememberError(resolved.error());
        return nullptr;
    }
    const auto source = toUtf8(*resolved);
    return _fileSystem.Open(source.c_str(), "rb");
}

void AssetIo::Close(Assimp::IOStream* stream)
{
    _fileSystem.Close(stream);
}

auto AssetIo::resolve(const char* path) const -> Result<std::filesystem::path>
{
    if (path == nullptr || *path == '\0')
    {
        return std::unexpected {makeError(ErrorCode::InvalidArgument, "Asset reference path is empty")};
    }
    auto portable = std::string {path};
    std::ranges::replace(portable, '\\', '/');
    const auto input = std::filesystem::path {
        std::u8string {portable.begin(), portable.end()}
    };
    if (input.has_root_path() && !input.is_absolute())
    {
        return std::unexpected {makeError(ErrorCode::InvalidArgument, "Invalid rooted asset reference")};
    }
    const auto canonical =
        canonicalPath(input.is_absolute() ? input : _sourceDirectory / input, "Could not resolve asset reference");
    if (!canonical || !isWithinRoot(_root, *canonical))
    {
        return std::unexpected {makeError(ErrorCode::InvalidArgument, "Asset reference escapes the asset root")};
    }
    return *canonical;
}

auto AssetIo::getLastError() const noexcept -> const std::optional<Error>&
{
    return _lastError;
}

void AssetIo::rememberError(Error error) const
{
    _lastError = std::move(error);
}
}
