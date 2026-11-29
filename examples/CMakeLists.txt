if(TARGET Panda::Tools)
    add_subdirectory(simple_scene)
endif()
if(TARGET Panda::Panda AND TARGET Panda::Tools)
    add_subdirectory(offscreen_rendering)
    add_subdirectory(custom_shaders)
    add_subdirectory(custom_shader_shadows)
    add_subdirectory(gpu_particles)
endif()
if(TARGET Panda::Scene AND TARGET Panda::Tools)
    add_subdirectory(scene_demo)
    add_executable(panda_example_app
        application/main.cpp
        application/Application.cpp
        application/AssetSources.cpp
        application/SceneJson.cpp
        application/ScenePersistence.cpp)
    add_executable(Panda::Example::App ALIAS panda_example_app)
    set_target_properties(panda_example_app PROPERTIES
        FOLDER "Panda/Examples"
        UNITY_BUILD "${PANDA_ENABLE_UNITY}")
    target_link_libraries(panda_example_app PRIVATE Panda::Scene Panda::Tools nlohmann_json::nlohmann_json)
    # Cppcheck skips the system header that defines the external serialization macro.
    set_property(TARGET panda_example_app PROPERTY
        PANDA_CPPCHECK_DEFINITIONS "NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(Type,...)=")
    panda_configure_target(panda_example_app)
endif()
add_subdirectory(buffer_allocation)
add_subdirectory(error_handling)
if(TARGET Panda::Cuda)
    add_subdirectory(cuda_connection)
endif()
