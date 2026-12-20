#pragma once

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <panda/EngineOptions.hpp>
#include <panda/rendering/SampleCount.hpp>
#include <panda/rendering/TextureFilteringPreset.hpp>
#include <string>

namespace panda_bench
{
inline constexpr std::uint32_t defaultSmokeWindowWidth {1280};
inline constexpr std::uint32_t defaultSmokeWindowHeight {720};
inline constexpr std::uint32_t defaultSmokeLightCount {65};
inline constexpr std::uint32_t defaultSmokeShadowedLightCount {65};
inline constexpr std::uint32_t maximumSmokeLightCount {1000};
inline constexpr std::uint32_t defaultParticleCount {10'000};

struct Options
{
    std::string profile {"smoke"};
    std::filesystem::path outputDirectory {"results"};
    std::uint32_t windowWidth {defaultSmokeWindowWidth};
    std::uint32_t windowHeight {defaultSmokeWindowHeight};
    std::uint32_t lightCount {defaultSmokeLightCount};
    std::uint32_t shadowedLightCount {defaultSmokeShadowedLightCount};
    std::uint32_t particleCount {defaultParticleCount};
    panda::EngineOptions::PresentationMode presentationMode {panda::EngineOptions::PresentationMode::Fifo};
    panda::rendering::SampleCount sampleCount {panda::rendering::SampleCount::Four};
    panda::rendering::TextureFilteringPreset textureFilteringPreset {
        panda::rendering::TextureFilteringPreset::Anisotropic8x};
    std::chrono::seconds warmupDuration {1};
    std::chrono::seconds measurementDuration {3};
    std::size_t runCount {1};
    bool showHelp {false};
};

[[nodiscard]] auto parseArguments(int argumentCount, char** arguments) -> std::expected<Options, std::string>;
[[nodiscard]] auto usage() -> std::string;
}
