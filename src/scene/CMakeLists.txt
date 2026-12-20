panda_add_component(panda_scene
    ALIAS Panda::Scene
    INCLUDE_DIRECTORY "${PROJECT_SOURCE_DIR}/include/scene"
    SOURCES
        Entity.cpp
        Scene.cpp
        SceneState.cpp
        SceneDocumentAdapter.cpp
        SceneRenderViewBuilder.cpp
        SceneTransformMath.cpp
    PUBLIC_HEADERS
        panda/scene/Entity.hpp
        panda/scene/ObjectId.hpp
        panda/scene/Scene.hpp
    PRIVATE_HEADERS
        SceneDocument.hpp
        SceneState.hpp
        SceneDocumentAdapter.hpp
        SceneRenderViewBuilder.hpp
        SceneTransformMath.hpp
    LIBRARIES PUBLIC Panda::Core)
target_link_libraries(panda_scene PRIVATE panda_base_internal panda_core_internal)
