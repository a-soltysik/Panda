panda_add_test(panda_unit_window unit
    SOURCES Window.cpp
    LIBRARIES Panda::Tools
    MOCKS PandaTest::GlfwMock)

panda_add_test(panda_unit_image_writer unit
    SOURCES ImageWriter.cpp
    LIBRARIES Panda::Tools PandaTest::TemporaryDirectory)
