#pragma once

#include <assimp/DefaultIOSystem.h>

#include <assimp/IOSystem.hpp>
#include <filesystem>
#include <optional>
#include <panda/base/Error.hpp>
#include <string>

namespace panda::import::detail
{
struct ResolvedAssetPaths
{
    std::filesystem::path root;
    std::filesystem::path source;
    std::filesystem::path relativeSource;
};

[[nodiscard]] auto resolveAssetPaths(const std::filesystem::path& root, const std::filesystem::path& source)
    -> Result<ResolvedAssetPaths>;
[[nodiscard]] auto toUtf8(const std::filesystem::path& path) -> std::string;

class AssetIo final : public Assimp::IOSystem
{
public:
    AssetIo(std::filesystem::path root, const std::filesystem::path& source);

    [[nodiscard]] auto Exists(const char* path) const -> bool override;
    [[nodiscard]] auto getOsSeparator() const -> char override;
    [[nodiscard]] auto Open(const char* path, const char* mode = "rb") -> Assimp::IOStream* override;
    void Close(Assimp::IOStream* stream) override;
    [[nodiscard]] auto resolve(const char* path) const -> Result<std::filesystem::path>;
    [[nodiscard]] auto getLastError() const noexcept -> const std::optional<Error>&;

private:
    void rememberError(Error error) const;

    std::filesystem::path _root;
    std::filesystem::path _sourceDirectory;
    Assimp::DefaultIOSystem _fileSystem;
    mutable std::optional<Error> _lastError;
};
}
