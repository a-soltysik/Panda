#pragma once
#include <cstddef>
#include <panda/Error.hpp>

#include "SceneState.hpp"

namespace panda::scene::detail
{
class SceneRenderViewBuilder final
{
public:
    explicit SceneRenderViewBuilder(SceneState& scene);

    [[nodiscard]] auto build(float aspectRatio) -> Result<panda::rendering::RenderView>;

private:
    struct CameraProjectionInput
    {
        const glm::mat4& world;
        const glm::mat4& projection;
    };

    [[nodiscard]] static auto makeCameraFromProjection(CameraProjectionInput input)
        -> Result<panda::rendering::RenderCamera>;
    [[nodiscard]] static auto makeCamera(const glm::mat4& world,
                                         const panda::rendering::PerspectiveLens& lens,
                                         float aspectRatio) -> Result<panda::rendering::RenderCamera>;
    [[nodiscard]] static auto makeCamera(const glm::mat4& world,
                                         const panda::rendering::OrthographicLens& lens,
                                         float aspectRatio) -> Result<panda::rendering::RenderCamera>;
    [[nodiscard]] auto activeRenderCamera(float aspectRatio) -> Result<panda::rendering::RenderCamera>;
    [[nodiscard]] auto appendRenderObject(std::size_t index, panda::rendering::RenderView& view) -> Result<void>;
    [[nodiscard]] auto appendLight(std::size_t index, panda::rendering::RenderView& view) -> Result<void>;
    [[nodiscard]] auto collectRenderObjects(panda::rendering::RenderView& view) -> Result<void>;

    SceneState& _scene;
};
}
