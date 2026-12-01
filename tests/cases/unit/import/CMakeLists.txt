panda_add_test(panda_unit_texture_decoder unit
    INCLUDE_DIRECTORIES "${PROJECT_SOURCE_DIR}/src/import"
    SOURCES TextureDecoder.cpp
    LIBRARIES Panda::Import assimp)
