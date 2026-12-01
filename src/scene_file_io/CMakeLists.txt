panda_add_component(panda_scene_file_io
    ALIAS Panda::SceneFileIO
    INCLUDE_DIRECTORY "${PROJECT_SOURCE_DIR}/include/scene_file_io"
    SOURCES SceneFile.cpp SceneJson.cpp
    PUBLIC_HEADERS panda/scene/SceneFile.hpp
    PRIVATE_HEADERS SceneFileAssets.hpp
    LIBRARIES PUBLIC Panda::Scene PRIVATE Panda::Import panda_core_internal nlohmann_json::nlohmann_json
    CPPCHECK_DEFINITIONS "NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(Type,...)=")
target_include_directories(panda_scene_file_io PRIVATE "${PROJECT_SOURCE_DIR}/src/scene")
