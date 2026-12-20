cmake_minimum_required(VERSION 3.28)

include(cmake/Options.cmake)
if(PANDA_DOCS_ONLY)
    project(PandaDocumentation LANGUAGES NONE)
    set_property(GLOBAL PROPERTY USE_FOLDERS ON)
    include(cmake/DocumentationChecks.cmake)
    return()
endif()

include(cmake/MsvcEnvironment.cmake)
project(Panda VERSION 1.0.0 LANGUAGES CXX) # x-release-please-version
if(PROJECT_IS_TOP_LEVEL)
    set_property(GLOBAL PROPERTY USE_FOLDERS ON)
endif()

if(NOT PANDA_BUILD_ENGINE AND (PANDA_BUILD_SCENE OR PANDA_BUILD_TOOLS OR PANDA_BUILD_WINDOW OR PANDA_BUILD_CUDA OR PANDA_BUILD_IMPORT OR
        PANDA_BUILD_EXAMPLES OR PANDA_BUILD_BENCHMARKS))
    message(FATAL_ERROR "PANDA_BUILD_SCENE, PANDA_BUILD_TOOLS, PANDA_BUILD_WINDOW, PANDA_BUILD_CUDA, PANDA_BUILD_IMPORT, PANDA_BUILD_EXAMPLES and PANDA_BUILD_BENCHMARKS require PANDA_BUILD_ENGINE=ON")
endif()
if(PANDA_BUILD_IMPORT AND NOT PANDA_BUILD_SCENE)
    message(FATAL_ERROR "PANDA_BUILD_IMPORT requires PANDA_BUILD_SCENE=ON")
endif()
if(PANDA_BUILD_SCENE_IO AND NOT PANDA_BUILD_IMPORT)
    message(FATAL_ERROR "PANDA_BUILD_SCENE_IO requires PANDA_BUILD_IMPORT=ON")
endif()
if(PANDA_BUILD_BENCHMARKS AND NOT PANDA_BUILD_TOOLS)
    message(FATAL_ERROR "PANDA_BUILD_BENCHMARKS requires PANDA_BUILD_TOOLS=ON for panda-bench")
endif()
if(PANDA_BUILD_BENCHMARKS AND NOT PANDA_BUILD_WINDOW)
    message(FATAL_ERROR "PANDA_BUILD_BENCHMARKS requires PANDA_BUILD_WINDOW=ON for the Vulkan smoke window")
endif()
include(cmake/CompilerWarnings.cmake)
include(cmake/Coverage.cmake)
include(cmake/Sanitizers.cmake)
include(cmake/Stacktrace.cmake)
if(PANDA_BUILD_ENGINE)
    find_package(Vulkan 1.3 REQUIRED)
endif()
include(cmake/Dependencies.cmake)
if(PANDA_BUILD_CUDA)
    find_package(CUDAToolkit REQUIRED)
endif()
include(cmake/StaticAnalysis.cmake)
include(cmake/Formatting.cmake)
include(cmake/Targets.cmake)
include(cmake/BuiltinShaders.cmake)
include(cmake/ShaderResources.cmake)

if(PANDA_BUILD_TESTS)
    enable_testing()
endif()

add_subdirectory(src)

if(PANDA_BUILD_EXAMPLES)
    add_subdirectory(examples)
endif()

if(PANDA_BUILD_BENCHMARKS)
    add_subdirectory(benchmarks)
endif()

if(PANDA_BUILD_TESTS)
    add_subdirectory(tests)
endif()

if(PANDA_BUILD_DOCS)
    add_subdirectory(docs/api)
endif()

if(PANDA_BUILD_DOC_CHECKS)
    include(cmake/DocumentationChecks.cmake)
endif()

panda_finalize_format_checks()

if(PROJECT_IS_TOP_LEVEL AND CMAKE_EXPORT_COMPILE_COMMANDS AND NOT CMAKE_SOURCE_DIR STREQUAL CMAKE_BINARY_DIR)
    set(database "${CMAKE_BINARY_DIR}/compile_commands.json")
    set(root_database "${CMAKE_SOURCE_DIR}/compile_commands.json")
    file(CREATE_LINK "${database}" "${root_database}" SYMBOLIC RESULT link_result)
    if(NOT link_result STREQUAL "0")
        # CMake generates the database after configuration.
        add_custom_target(panda_compile_commands ALL
                COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${database}" "${root_database}"
                DEPENDS "${database}"
                VERBATIM)
        set_target_properties(panda_compile_commands PROPERTIES FOLDER "Panda/Development")
    endif()
endif()
