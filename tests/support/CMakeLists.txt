add_library(panda_test_support INTERFACE)
set_target_properties(panda_test_support PROPERTIES FOLDER "Panda/Test support")
add_library(PandaTest::Support ALIAS panda_test_support)
target_link_libraries(panda_test_support INTERFACE panda_base GTest::gmock)
target_include_directories(panda_test_support INTERFACE "${CMAKE_CURRENT_SOURCE_DIR}")

add_subdirectory(mocks)

add_library(panda_test_log_capture STATIC LogCapture.cpp)
set_target_properties(panda_test_log_capture PROPERTIES FOLDER "Panda/Test support")
add_library(PandaTest::LogCapture ALIAS panda_test_log_capture)
target_link_libraries(panda_test_log_capture PUBLIC PandaTest::Support PRIVATE PandaTest::MockHeaders)
panda_configure_test(panda_test_log_capture HEADERS
    LogCapture.hpp
    ScopedMock.hpp
    mocks/panda/base/SinkMock.hpp)

add_library(panda_test_temporary_directory STATIC TemporaryDirectory.cpp)
set_target_properties(panda_test_temporary_directory PROPERTIES FOLDER "Panda/Test support")
target_link_libraries(panda_test_temporary_directory PUBLIC panda_base)
target_include_directories(panda_test_temporary_directory PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
panda_configure_test(panda_test_temporary_directory HEADERS TemporaryDirectory.hpp)
add_library(PandaTest::TemporaryDirectory ALIAS panda_test_temporary_directory)

if(TARGET Panda::Panda)
    add_library(panda_test_rendering_support STATIC RenderingTestSupport.cpp)
    set_target_properties(panda_test_rendering_support PROPERTIES FOLDER "Panda/Test support")
    target_link_libraries(panda_test_rendering_support PUBLIC Panda::Panda PandaTest::Support)
    panda_configure_test(panda_test_rendering_support HEADERS RenderingTestSupport.hpp TestGeometry.hpp)
    add_library(PandaTest::RenderingSupport ALIAS panda_test_rendering_support)
endif()
