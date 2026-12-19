if(PANDA_BUILD_ENGINE OR PANDA_BUILD_PHYSICS OR PANDA_BUILD_TOOLS OR PANDA_BUILD_IMPORT OR PANDA_BUILD_TESTS OR PANDA_BUILD_BENCHMARKS)
    if(NOT COMMAND CPMAddPackage)
        include("${CMAKE_CURRENT_LIST_DIR}/CPM.cmake")
    endif()
endif ()

macro(panda_add_dependency name version)
    message(STATUS "CPM: Adding library ${name}@${version}")
    set(panda_dependency_log_level "${CMAKE_MESSAGE_LOG_LEVEL}")
    set(CMAKE_MESSAGE_LOG_LEVEL WARNING)
    CPMAddPackage(NAME ${name} VERSION ${version} ${ARGN})
    set(CMAKE_MESSAGE_LOG_LEVEL "${panda_dependency_log_level}")
endmacro()

if (PANDA_BUILD_WINDOW)
    # GLFW 3.4 implements the optional Panda::Window component; Panda::Tools is platform-neutral.
    panda_add_dependency(glfw 3.4
            GIT_TAG 3.4
            GITHUB_REPOSITORY glfw/glfw
            SYSTEM YES
            OPTIONS
            "GLFW_LIBRARY_TYPE STATIC"
            "GLFW_BUILD_EXAMPLES OFF"
            "GLFW_BUILD_TESTS OFF"
            "GLFW_BUILD_DOCS OFF"
            "GLFW_INSTALL OFF"
    )
    panda_enable_sanitizers(glfw)
endif()

if(PANDA_BUILD_ENGINE)
    panda_add_dependency(imgui 1.93.1
            GIT_TAG v1.93.1
            GITHUB_REPOSITORY ocornut/imgui
            DOWNLOAD_ONLY YES)

    add_library(panda_imgui_core STATIC
            "${imgui_SOURCE_DIR}/imgui.cpp"
            "${imgui_SOURCE_DIR}/imgui_draw.cpp"
            "${imgui_SOURCE_DIR}/imgui_tables.cpp"
            "${imgui_SOURCE_DIR}/imgui_widgets.cpp"
            "${imgui_SOURCE_DIR}/backends/imgui_impl_vulkan.cpp")
    set_target_properties(panda_imgui_core PROPERTIES
            CXX_STANDARD 17
            CXX_STANDARD_REQUIRED ON
            CXX_EXTENSIONS OFF
            FOLDER "Panda/Dependencies")
    target_include_directories(panda_imgui_core SYSTEM PUBLIC "${imgui_SOURCE_DIR}")
    target_link_libraries(panda_imgui_core PUBLIC Vulkan::Vulkan)

endif()

if(PANDA_BUILD_WINDOW)
    add_library(panda_imgui_glfw STATIC "${imgui_SOURCE_DIR}/backends/imgui_impl_glfw.cpp")
    set_target_properties(panda_imgui_glfw PROPERTIES
            CXX_STANDARD 17
            CXX_STANDARD_REQUIRED ON
            CXX_EXTENSIONS OFF
            FOLDER "Panda/Dependencies")
    target_include_directories(panda_imgui_glfw SYSTEM PUBLIC "${imgui_SOURCE_DIR}")
    target_compile_definitions(panda_imgui_glfw PRIVATE GLFW_INCLUDE_NONE)
    target_link_libraries(panda_imgui_glfw PUBLIC panda_imgui_core PRIVATE
            "$<$<NOT:$<IN_LIST:glfw,$<TARGET_PROPERTY:PANDA_TEST_REPLACEMENTS>>>:glfw>")
    add_library(Panda::WindowGuiBackend ALIAS panda_imgui_glfw)
endif()

if (PANDA_BUILD_TOOLS OR PANDA_BUILD_IMPORT)
    # stb 1.18 supplies the private image codec used by Tools and Import.
    panda_add_dependency(stb 1.18
            GIT_TAG 9600522de53973336fa033a289858a4354cbb04c
            GIT_SHALLOW FALSE
            GITHUB_REPOSITORY nothings/stb
            DOWNLOAD_ONLY YES)
endif ()

if (PANDA_BUILD_IMPORT)
    # Assimp 6.0.6 is private to optional import.
    function(panda_add_assimp_dependency)
        set(BUILD_SHARED_LIBS OFF)
        panda_add_dependency(assimp 6.0.6
                GIT_TAG v6.0.6
                GITHUB_REPOSITORY assimp/assimp
                SYSTEM YES
                OPTIONS
                "ASSIMP_BUILD_USE_CCACHE OFF"
                "ASSIMP_WARNINGS_AS_ERRORS OFF"
                "ASSIMP_BUILD_TESTS OFF"
                "ASSIMP_BUILD_SAMPLES OFF"
                "ASSIMP_BUILD_ASSIMP_TOOLS OFF"
                "ASSIMP_BUILD_ASSIMP_VIEW OFF"
                "ASSIMP_NO_EXPORT ON"
                "ASSIMP_INJECT_DEBUG_POSTFIX OFF"
                "ASSIMP_BUILD_ALL_IMPORTERS_BY_DEFAULT ON"
                "ASSIMP_INSTALL OFF"
        )
    endfunction()
    panda_add_assimp_dependency()
    if(MSVC)
        get_target_property(assimp_type assimp TYPE)
        if(assimp_type STREQUAL "STATIC_LIBRARY")
            # The static archive has no Windows DLL version resource.
            get_target_property(assimp_sources assimp SOURCES)
            list(FILTER assimp_sources EXCLUDE REGEX "[.]rc$")
            set_property(TARGET assimp PROPERTY SOURCES "${assimp_sources}")
        endif()
    endif()
endif ()

if(PANDA_BUILD_ENGINE OR PANDA_BUILD_PHYSICS)
    # GLM 1.0.3
    panda_add_dependency(glm 1.0.3
            GIT_TAG 1.0.3
            GITHUB_REPOSITORY g-truc/glm
            SYSTEM YES
            OPTIONS
            "GLM_BUILD_TESTS OFF"
            "GLM_BUILD_INSTALL OFF"
            "GLM_ENABLE_FAST_MATH OFF"
            "GLM_ENABLE_LANG_EXTENSIONS OFF"
            "GLM_DISABLE_AUTO_DETECTION OFF"
    )
    panda_enable_sanitizers(glm::glm)

    # SPIRV-Reflect checks custom shader interfaces at runtime.
    panda_add_dependency(spirv_reflect 1.4.341.0
            GIT_TAG vulkan-sdk-1.4.341.0
            GITHUB_REPOSITORY KhronosGroup/SPIRV-Reflect
            SYSTEM YES
            OPTIONS
            "SPIRV_REFLECT_EXECUTABLE OFF"
            "SPIRV_REFLECT_STATIC_LIB ON"
            "SPIRV_REFLECT_BUILD_TESTS OFF"
            "SPIRV_REFLECT_INSTALL OFF")
endif()

if (PANDA_BUILD_TESTS)
    # GoogleTest/gMock 1.18.0
    panda_add_dependency(googletest 1.18.0
            GIT_TAG v1.18.0
            GITHUB_REPOSITORY google/googletest
            SYSTEM YES
            OPTIONS
            "BUILD_GMOCK ON"
            "INSTALL_GTEST OFF"
            "gtest_build_tests OFF"
            "gmock_build_tests OFF"
            "gtest_force_shared_crt ON"
    )
    foreach(target IN ITEMS GTest::gtest GTest::gtest_main GTest::gmock GTest::gmock_main)
        panda_enable_sanitizers(${target})
    endforeach()
endif ()

if (PANDA_BUILD_BENCHMARKS)
    # argparse is private to the optional benchmark executable.
    panda_add_dependency(argparse 3.2.0
            GIT_TAG v3.2
            GITHUB_REPOSITORY p-ranav/argparse
            SYSTEM YES
            OPTIONS
            "ARGPARSE_BUILD_TESTS OFF"
            "ARGPARSE_BUILD_SAMPLES OFF"
            "ARGPARSE_INSTALL OFF"
    )
endif ()

if(PANDA_BUILD_BENCHMARKS OR PANDA_BUILD_SCENE_FILE_IO)
    # JSON is private to the Scene module and optional benchmark executable.
    panda_add_dependency(nlohmann_json 3.12.0
            GIT_TAG v3.12.0
            GITHUB_REPOSITORY nlohmann/json
            SYSTEM YES
            OPTIONS
            "JSON_BuildTests OFF"
            "JSON_Install OFF"
    )
endif ()
