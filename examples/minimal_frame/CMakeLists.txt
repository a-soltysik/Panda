add_executable(minimal_frame main.cpp)
set_target_properties(minimal_frame PROPERTIES
    FOLDER "Panda/Examples"
    UNITY_BUILD "${PANDA_ENABLE_UNITY}"
)

target_link_libraries(minimal_frame PRIVATE Panda::Core Panda::Window)
panda_configure_target(minimal_frame)
