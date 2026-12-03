if(TARGET Panda::Window)
    panda_add_test(panda_unit_window unit
        SOURCES Window.cpp
        LIBRARIES Panda::Window
        MOCKS PandaTest::GlfwMock)
endif()

if(TARGET Panda::Tools)
    panda_add_test(panda_unit_image_writer unit
        SOURCES ImageWriter.cpp
        LIBRARIES Panda::Tools PandaTest::TemporaryDirectory)
    panda_add_test(panda_unit_tools unit
        SOURCES CameraNavigation.cpp DebugDraw.cpp
        LIBRARIES Panda::Tools)
endif()
