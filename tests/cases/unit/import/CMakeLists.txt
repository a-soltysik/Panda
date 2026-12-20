panda_add_test(panda_unit_texture_decoder unit
    INCLUDE_DIRECTORIES "${PROJECT_SOURCE_DIR}/src/import"
    SOURCES TextureDecoder.cpp
    LIBRARIES Panda::Import assimp)

panda_add_test(panda_unit_import_aggregates unit
    SOURCES ImportAggregateDefaults.cpp
    LIBRARIES Panda::Import)
