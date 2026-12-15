add_executable(scene_hierarchy main.cpp)
set_target_properties(scene_hierarchy PROPERTIES
    FOLDER "Panda/Examples"
    UNITY_BUILD "${PANDA_ENABLE_UNITY}")
target_link_libraries(scene_hierarchy PRIVATE Panda::Scene Panda::Window)
panda_configure_target(scene_hierarchy)
