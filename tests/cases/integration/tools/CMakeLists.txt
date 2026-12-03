if(TARGET Panda::Window)
    panda_add_test(panda_integration_tools integration
        SOURCES WindowLifecycle.cpp
        LIBRARIES Panda::Window glfw)
endif()

if(TARGET Panda::Tools)
    panda_add_test(panda_integration_image_writer integration
        SOURCES ImageWriter.cpp
        LIBRARIES Panda::Tools PandaTest::TemporaryDirectory)
    target_include_directories(panda_integration_image_writer SYSTEM PRIVATE "${stb_SOURCE_DIR}")
endif()
