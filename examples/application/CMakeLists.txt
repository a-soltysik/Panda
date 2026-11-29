cmake_minimum_required(VERSION 3.28)
project(PandaApplication LANGUAGES CXX)

set(PANDA_SOURCE_TREE "${CMAKE_CURRENT_LIST_DIR}/../.." CACHE PATH "Panda source checkout")
get_filename_component(panda_source_tree "${PANDA_SOURCE_TREE}" ABSOLUTE)
if(NOT EXISTS "${panda_source_tree}/CMakeLists.txt")
    message(FATAL_ERROR "PANDA_SOURCE_TREE must point to the Panda source checkout")
endif()

set(PANDA_BUILD_ENGINE ON CACHE BOOL "" FORCE)
set(PANDA_BUILD_TOOLS ON CACHE BOOL "" FORCE)
set(PANDA_BUILD_CUDA OFF CACHE BOOL "" FORCE)
set(PANDA_BUILD_SCENE OFF CACHE BOOL "" FORCE)
set(PANDA_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(PANDA_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(PANDA_BUILD_BENCHMARKS OFF CACHE BOOL "" FORCE)
set(PANDA_BUILD_DOCS OFF CACHE BOOL "" FORCE)

add_subdirectory("${panda_source_tree}" "${CMAKE_CURRENT_BINARY_DIR}/panda")

add_executable(app main.cpp)
target_compile_features(app PRIVATE cxx_std_23)
target_link_libraries(app PRIVATE Panda::Panda Panda::Tools)
