add_executable(physics_demo main.cpp)
set_target_properties(physics_demo PROPERTIES
    FOLDER "Panda/Examples"
    UNITY_BUILD "${PANDA_ENABLE_UNITY}")
target_link_libraries(physics_demo PRIVATE Panda::PhysicsScene Panda::Tools Panda::Window)
panda_configure_target(physics_demo)
