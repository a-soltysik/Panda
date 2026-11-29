#pragma once

#include <panda/base/Error.hpp>
#include <panda/scene/Scene.hpp>
#include <string>
#include <string_view>
#include <vector>

namespace panda::application
{
struct AssetDocument
{
    scene::AssetId id {0};
    std::string type;
    std::string source;
};

struct ApplicationDocument
{
    scene::SceneDocument scene;
    std::vector<AssetDocument> assets;
};

[[nodiscard]] auto encodeApplicationDocument(const ApplicationDocument& document) -> Result<std::string>;
[[nodiscard]] auto decodeApplicationDocument(std::string_view text) -> Result<ApplicationDocument>;
}
