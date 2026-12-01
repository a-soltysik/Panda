#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <filesystem>
#include <fstream>
#include <ios>
#include <optional>
#include <panda/Engine.hpp>
#include <panda/base/Error.hpp>
#include <panda/diagnostics/Assert.hpp>
#include <panda/import/Importer.hpp>
#include <panda/resources/PixelFormat.hpp>
#include <panda/resources/Texture.hpp>
#include <string_view>
#include <utility>

#include "LogCapture.hpp"
#include "TemporaryDirectory.hpp"

namespace
{
auto writeConstantHdr(const std::filesystem::path& path) -> bool
{
    static constexpr auto header = std::string_view {"#?RADIANCE\nFORMAT=32-bit_rle_rgbe\n\n-Y 2 +X 2\n"};
    static constexpr auto pixel = std::array<std::byte, 4> {static_cast<std::byte>(128),
                                                            static_cast<std::byte>(64),
                                                            static_cast<std::byte>(32),
                                                            static_cast<std::byte>(129)};
    auto file = std::ofstream {path, std::ios::binary};
    file.write(header.data(), static_cast<std::streamsize>(header.size()));
    for (auto index = std::size_t {}; index < 4U; ++index)
    {
        file.write(reinterpret_cast<const char*>(pixel.data()), static_cast<std::streamsize>(pixel.size()));
    }
    return file.good();
}

class EnvironmentLoadingSystem : public testing::Test
{
protected:
    void SetUp() override
    {
        auto created =
            panda::Engine::create({.applicationName = "Panda environment loading", .enableValidation = true});
        if (!created && created.error().code == panda::ErrorCode::Unsupported)
        {
            GTEST_SKIP() << created.error().message;
        }
        ASSERT_TRUE(created) << created.error().message;
        _engine.emplace(std::move(*created));
    }

    void TearDown() override
    {
        _engine.reset();
        panda::test::expectNoLogErrors(_records);
    }

    auto engine() -> panda::Engine&
    {
        return panda::expect(_engine, "Environment loading test requires an Engine");
    }

    panda::test::TemporaryDirectory directory;

private:
    std::optional<panda::Engine> _engine;
    panda::test::LogRecords _records;
    panda::test::ProcessSinkRegistration _capture {_records};
};
}

TEST_F(EnvironmentLoadingSystem, LoadsRadianceHdrIntoSkyboxAndLightingMaps)
{
    const auto path = directory.getPath() / "environment.hdr";
    ASSERT_TRUE(writeConstantHdr(path));
    const auto loaded = panda::import::Importer::loadEnvironment(engine(), directory.getPath(), "environment.hdr");

    ASSERT_TRUE(loaded) << loaded.error().message;
    EXPECT_TRUE(loaded->skybox.isValid());
    EXPECT_EQ(loaded->skybox.getType(), panda::TextureType::CubeMap);
    EXPECT_EQ(loaded->skybox.getFormat(), panda::PixelFormat::Rgba16Float);
    EXPECT_EQ(loaded->skybox.getExtent(), (glm::uvec2 {1024, 1024}));
    EXPECT_EQ(loaded->skybox.getMipLevels(), 1U);
    EXPECT_EQ(loaded->lighting.diffuseIrradiance.getExtent(), (glm::uvec2 {32, 32}));
    EXPECT_EQ(loaded->lighting.specularRadiance.getExtent(), (glm::uvec2 {128, 128}));
    EXPECT_EQ(loaded->lighting.specularRadiance.getMipLevels(), 8U);
}

TEST_F(EnvironmentLoadingSystem, ReportsAnUnavailableSourceFile)
{
    const auto loaded = panda::import::Importer::loadEnvironment(engine(), directory.getPath(), "missing.hdr");

    ASSERT_FALSE(loaded);
    EXPECT_EQ(loaded.error().code, panda::ErrorCode::InvalidArgument);
}

TEST_F(EnvironmentLoadingSystem, RejectsAbsoluteSourcePaths)
{
    const auto loaded = panda::import::Importer::loadEnvironment(engine(),
                                                                 directory.getPath(),
                                                                 directory.getPath() / "environment.hdr");

    ASSERT_FALSE(loaded);
    EXPECT_EQ(loaded.error().code, panda::ErrorCode::InvalidArgument);
}
