if(PANDA_BUILD_TOOLS)
    set(panda_tools_sources
        camera/Navigation.cpp
        debug/Draw.cpp
        image/StbImageWriter.cpp
        image/Writer.cpp)
    set(panda_tools_public_headers
        panda/tools/camera/Navigation.hpp
        panda/tools/debug/Draw.hpp
        panda/tools/image/Writer.hpp)

    panda_add_component(panda_tools
        ALIAS Panda::Tools
        INCLUDE_DIRECTORY "${PROJECT_SOURCE_DIR}/include/tools"
        SOURCES ${panda_tools_sources}
        PUBLIC_HEADERS ${panda_tools_public_headers}
        LIBRARIES PUBLIC Panda::Core panda_imgui_core glm::glm)
    target_include_directories(panda_tools SYSTEM PRIVATE "${stb_SOURCE_DIR}")
    set_source_files_properties("${CMAKE_CURRENT_SOURCE_DIR}/image/StbImageWriter.cpp" PROPERTIES SKIP_LINTING ON)
endif()

if(PANDA_BUILD_WINDOW)
    panda_add_component(panda_window
        ALIAS Panda::Window
        INCLUDE_DIRECTORY "${PROJECT_SOURCE_DIR}/include/window"
        SOURCES gui/Window.cpp gui/GlfwSession.cpp
        PUBLIC_HEADERS panda/window/Window.hpp
        PRIVATE_HEADERS gui/GlfwSession.hpp
        LIBRARIES PUBLIC Panda::Core PRIVATE
            "$<$<NOT:$<IN_LIST:glfw,$<TARGET_PROPERTY:PANDA_TEST_REPLACEMENTS>>>:glfw>"
            Panda::WindowGuiBackend)
endif()
