add_executable(panda-bench
    src/Arguments.cpp
    src/Report.cpp
    src/ReferenceGeometry.cpp
    src/Statistics.cpp
    src/main.cpp
    src/Benchmark.cpp
    src/Benchmark.hpp
    src/SmokeRun.cpp
    src/SmokeRun.hpp
    src/SmokeRunBackend.hpp
    src/ParticleScene.cpp
    src/ParticleScene.hpp
    src/VulkanSmokeRunBackend.cpp
    src/VulkanSmokeRunBackend.hpp
    src/panda_bench/Arguments.hpp
    src/panda_bench/Report.hpp
    src/panda_bench/ReferenceGeometry.hpp
    src/panda_bench/Statistics.hpp
)
set_target_properties(panda-bench PROPERTIES
    UNITY_BUILD "${PANDA_ENABLE_UNITY}"
    FOLDER "Panda/Benchmarks"
)
target_include_directories(panda-bench PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src")
target_link_libraries(panda-bench PRIVATE
    Panda::Panda Panda::Tools Panda::Window argparse::argparse nlohmann_json::nlohmann_json)

set(PANDA_BENCH_GENERATED_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/generated")
set(PANDA_BENCH_REVISION_HEADER "${PANDA_BENCH_GENERATED_DIRECTORY}/panda_bench/Revision.hpp")
add_custom_target(panda_bench_revision
    COMMAND "${CMAKE_COMMAND}"
            "-DPANDA_SOURCE_DIR=${PROJECT_SOURCE_DIR}"
            "-DPANDA_OUTPUT_FILE=${PANDA_BENCH_REVISION_HEADER}"
            -P "${PROJECT_SOURCE_DIR}/cmake/UpdateBenchmarkRevision.cmake"
    BYPRODUCTS "${PANDA_BENCH_REVISION_HEADER}"
    VERBATIM)
set_target_properties(panda_bench_revision PROPERTIES FOLDER "Panda/Benchmarks")
add_dependencies(panda-bench panda_bench_revision)
target_include_directories(panda-bench PRIVATE "${PANDA_BENCH_GENERATED_DIRECTORY}")
target_compile_definitions(panda-bench PRIVATE
    "PANDA_BENCH_COMPILER=\"${CMAKE_CXX_COMPILER_ID} ${CMAKE_CXX_COMPILER_VERSION}\""
    "PANDA_BENCH_OS=\"${CMAKE_SYSTEM_NAME} ${CMAKE_SYSTEM_VERSION}\""
    "PANDA_BENCH_BUILD_MODE=\"$<CONFIG>\""
)
panda_configure_target(panda-bench
    "${CMAKE_CURRENT_SOURCE_DIR}/src/panda_bench/Arguments.hpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/panda_bench/Report.hpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/panda_bench/ReferenceGeometry.hpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/panda_bench/Statistics.hpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/Benchmark.hpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/SmokeRun.hpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/SmokeRunBackend.hpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/ParticleScene.hpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/VulkanSmokeRunBackend.hpp"
)
panda_add_shaders(panda-bench
    NAMESPACE demo::particle_shader
    SOURCE_ROOT "${PROJECT_SOURCE_DIR}/benchmarks/shaders/gpu_particles"
    SOURCES particle.vert particle.frag)
if(TARGET panda_static_analysis)
    add_dependencies(panda_static_analysis panda_bench_revision)
endif()
