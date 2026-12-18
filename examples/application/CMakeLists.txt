add_executable(panda_example_app
    main.cpp
    Application.cpp
    ApplicationEditor.cpp
    ApplicationOptions.cpp
    ApplicationScene.cpp)
add_executable(Panda::Example::App ALIAS panda_example_app)
set_target_properties(panda_example_app PROPERTIES
    FOLDER "Panda/Examples"
    UNITY_BUILD "${PANDA_ENABLE_UNITY}")
target_link_libraries(panda_example_app PRIVATE
    Panda::SceneFileIO Panda::Import Panda::Tools Panda::Window panda_base_internal)
file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/assets/fruit"
                    "${CMAKE_CURRENT_BINARY_DIR}/assets/furniture"
                    "${CMAKE_CURRENT_BINARY_DIR}/assets/studio")
set(application_assets
    assets/fruit/fruit-bowl.glb
    assets/furniture/wooden-table.glb
    assets/studio/brown_photostudio_02_4k.hdr)
foreach(asset IN LISTS application_assets)
    configure_file("${asset}" "${asset}" COPYONLY)
endforeach()
target_compile_definitions(panda_example_app PRIVATE
    PANDA_EXAMPLE_ASSET_ROOT="${CMAKE_CURRENT_BINARY_DIR}")
panda_configure_target(panda_example_app)
