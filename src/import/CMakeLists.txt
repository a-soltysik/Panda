panda_add_component(panda_import
    ALIAS Panda::Import
    INCLUDE_DIRECTORY "${PROJECT_SOURCE_DIR}/include/import"
    SOURCES
        Importer.cpp
        Environment.cpp
        AssetIo.cpp
        MeshGeometry.cpp
        MeshUpload.cpp
        MaterialTextures.cpp
        TextureDecoder.cpp
        SceneInstantiation.cpp
    PUBLIC_HEADERS panda/import/Importer.hpp
    PRIVATE_HEADERS AssetIo.hpp AssimpScene.hpp TextureDecoder.hpp
    LIBRARIES PUBLIC Panda::Scene PRIVATE assimp)

target_include_directories(panda_import SYSTEM PRIVATE "${stb_SOURCE_DIR}")

# Assimp's glTF filter enums live in a private header of the pinned dependency.
get_target_property(assimp_code_directory assimp SOURCE_DIR)
cmake_path(GET assimp_code_directory PARENT_PATH assimp_source_directory)
get_directory_property(assimp_header_definitions DIRECTORY "${assimp_code_directory}" COMPILE_DEFINITIONS)
list(FILTER assimp_header_definitions INCLUDE REGEX "^(ASSIMP_BUILD_NO_EXPORT|RAPIDJSON_[A-Z0-9_]+)(=|$)")
target_include_directories(panda_import SYSTEM PRIVATE
    "${assimp_code_directory}"
    "${assimp_source_directory}/contrib/rapidjson/include")
target_compile_definitions(panda_import PRIVATE ${assimp_header_definitions})

target_include_directories(panda_import PRIVATE "${PROJECT_SOURCE_DIR}/src/scene")
target_link_libraries(panda_import PRIVATE panda_base_internal panda_core_internal)
set_target_properties(panda_import PROPERTIES OUTPUT_NAME panda_import)
