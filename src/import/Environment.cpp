#include <chrono>
#include <cstdint>
#include <exception>
#include <expected>
#include <filesystem>
#include <new>
#include <panda/Engine.hpp>
#include <panda/base/Error.hpp>
#include <panda/import/Importer.hpp>
#include <panda/rendering/RenderView.hpp>
#include <panda/resources/PixelFormat.hpp>
#include <panda/resources/ResourceManager.hpp>
#include <panda/resources/Texture.hpp>
#include <panda/submission/CompletionPoint.hpp>
#include <panda/submission/SubmissionManager.hpp>
#include <panda/submission/UploadBatch.hpp>
#include <span>
#include <stdexcept>
#include <utility>

#include "AssetIo.hpp"
#include "EnvironmentMap.hpp"
#include "TextureDecoder.hpp"

namespace panda::import
{
namespace
{
constexpr auto environmentMapSizes = panda::detail::EnvironmentMapSizes {
    .skyboxFaceSize = 1024, .specularFaceSize = 128, .diffuseFaceSize = 32, .diffuseSampleCount = 64};
constexpr auto environmentSpecularSamplesPerTexel = std::uint32_t {128};
constexpr auto environmentUploadTimeout = std::chrono::seconds {30};

auto loadEnvironmentMaps(const detail::ResolvedAssetPaths& paths) -> Result<panda::detail::EnvironmentMapData>
{
    auto filesystem = detail::AssetIo {paths.root, paths.source};
    const auto sourceFile = detail::toUtf8(paths.source.filename());
    auto bytes = detail::readImageBytes(filesystem, sourceFile.c_str());
    if (!bytes)
    {
        return std::unexpected {std::move(bytes.error())};
    }
    auto decoded = detail::decodeHdrImage(*bytes);
    if (!decoded)
    {
        return std::unexpected {std::move(decoded.error())};
    }
    return panda::detail::projectEquirectangularEnvironmentMap(
        {
            .extent = {decoded->width, decoded->height},
            .rgb = std::span<const float> {decoded->rgb}
    },
        environmentMapSizes);
}

auto createEnvironmentTexture(const ResourceManager& resources,
                              const panda::detail::EnvironmentMapMip& mip,
                              TextureMipPolicy mipPolicy) -> Result<Texture>
{
    return resources.createTexture({.extent = mip.extent,
                                    .format = PixelFormat::Rgba16Float,
                                    .usage = TextureUsage::TransferDestination | TextureUsage::Sampled,
                                    .mipPolicy = mipPolicy,
                                    .specularEnvironmentSamplesPerTexel = environmentSpecularSamplesPerTexel,
                                    .type = TextureType::CubeMap});
}

auto uploadEnvironmentMap(UploadBatch& upload, const Texture& texture, const panda::detail::EnvironmentMapMip& mip)
    -> Result<void>
{
    for (auto face = std::uint32_t {}; face < mip.faces.size(); ++face)
    {
        if (auto result = upload.write(texture,
                                       std::as_bytes(std::span {mip.faces.at(face)}),
                                       {.extent = mip.extent, .arrayLayer = face});
            !result)
        {
            return std::unexpected {std::move(result.error())};
        }
    }
    return {};
}

auto uploadEnvironmentMaps(UploadBatch& upload,
                           const Environment& environment,
                           const panda::detail::EnvironmentMapData& maps) -> Result<void>
{
    if (auto result = uploadEnvironmentMap(upload, environment.skybox, maps.skybox); !result)
    {
        return std::unexpected {std::move(result.error())};
    }
    if (auto result = uploadEnvironmentMap(upload, environment.lighting.specularRadiance, maps.specularSource); !result)
    {
        return std::unexpected {std::move(result.error())};
    }
    if (auto result = uploadEnvironmentMap(upload, environment.lighting.diffuseIrradiance, maps.diffuseIrradiance);
        !result)
    {
        return std::unexpected {std::move(result.error())};
    }
    return {};
}

auto waitForEnvironmentUpload(const SubmissionManager& submissions, UploadBatch& upload) -> Result<void>
{
    auto completion = upload.submit();
    if (!completion)
    {
        return std::unexpected {std::move(completion.error())};
    }
    auto status = submissions.wait(*completion, environmentUploadTimeout);
    if (!status)
    {
        return std::unexpected {std::move(status.error())};
    }
    if (*status != WaitStatus::Completed)
    {
        return std::unexpected {makeError(ErrorCode::Timeout, "Environment texture upload timed out")};
    }
    return {};
}

auto uploadEnvironment(const SubmissionManager& submissions,
                       const Environment& environment,
                       const panda::detail::EnvironmentMapData& maps) -> Result<void>
{
    auto upload = submissions.createUploadBatch();
    if (!upload)
    {
        return std::unexpected {std::move(upload.error())};
    }
    if (auto result = uploadEnvironmentMaps(*upload, environment, maps); !result)
    {
        return std::unexpected {std::move(result.error())};
    }
    return waitForEnvironmentUpload(submissions, *upload);
}

auto createEnvironment(const ResourceManager& resources,
                       const SubmissionManager& submissions,
                       const panda::detail::EnvironmentMapData& maps) -> Result<Environment>
{
    auto skybox = createEnvironmentTexture(resources, maps.skybox, TextureMipPolicy::SingleLevel);
    if (!skybox)
    {
        return std::unexpected {std::move(skybox.error())};
    }
    auto specular =
        createEnvironmentTexture(resources, maps.specularSource, TextureMipPolicy::GenerateSpecularEnvironment);
    if (!specular)
    {
        return std::unexpected {std::move(specular.error())};
    }
    auto diffuse = createEnvironmentTexture(resources, maps.diffuseIrradiance, TextureMipPolicy::SingleLevel);
    if (!diffuse)
    {
        return std::unexpected {std::move(diffuse.error())};
    }
    auto environment = Environment {
        .lighting = {.diffuseIrradiance = std::move(*diffuse), .specularRadiance = std::move(*specular)},
        .skybox = std::move(*skybox)
    };
    if (auto uploaded = uploadEnvironment(submissions, environment, maps); !uploaded)
    {
        return std::unexpected {std::move(uploaded.error())};
    }
    return environment;
}

auto importEnvironment(const Engine& engine, const detail::ResolvedAssetPaths& paths) -> Result<Environment>
{
    return loadEnvironmentMaps(paths).and_then([&](const panda::detail::EnvironmentMapData& maps) {
        return createEnvironment(engine.getResourceManager(), engine.getSubmissionManager(), maps);
    });
}
}

auto Importer::loadEnvironment(const Engine& engine,
                               const std::filesystem::path& assetRoot,
                               const std::filesystem::path& sourceFile) -> Result<Environment>
{
    if (!engine.isValid())
    {
        return std::unexpected {makeError(ErrorCode::InvalidArgument, "Environment import requires a live Engine")};
    }
    try
    {
        return detail::resolveAssetPaths(assetRoot, sourceFile).and_then([&](const detail::ResolvedAssetPaths& paths) {
            return importEnvironment(engine, paths);
        });
    }
    catch (const std::invalid_argument& error)
    {
        return std::unexpected {makeError(ErrorCode::InvalidArgument, error.what())};
    }
    catch (const std::bad_alloc&)
    {
        return std::unexpected {makeError(ErrorCode::ResourceExhausted, "Could not allocate environment map data")};
    }
    catch (const std::length_error&)
    {
        return std::unexpected {makeError(ErrorCode::ResourceExhausted, "Environment map data is too large")};
    }
    catch (const std::exception& error)
    {
        return std::unexpected {makeError(ErrorCode::BackendFailure, error.what())};
    }
}
}
