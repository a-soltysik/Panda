#pragma once

#include <filesystem>
#include <string>

namespace panda::detail
{
struct SceneAssetOrigin
{
    std::filesystem::path file;
    std::string selector;
};

}
