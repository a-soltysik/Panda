add_executable(compute_backend_demo
    main.cpp
    ComputeBackend.hpp
    ComputeScene.hpp ComputeScene.cpp
    ParticleData.hpp ParticleData.cpp
    vulkan/VulkanBackend.hpp vulkan/VulkanBackend.cpp)
set_target_properties(compute_backend_demo PROPERTIES
    FOLDER "Panda/Examples/Compute"
    UNITY_BUILD "${PANDA_ENABLE_UNITY}")
target_include_directories(compute_backend_demo PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(compute_backend_demo PRIVATE Panda::Panda Panda::Tools Panda::Window)
panda_configure_target(compute_backend_demo)
panda_add_shaders(compute_backend_demo
    NAMESPACE demo::compute
    SOURCES particles.vert particles.frag vulkan/advance.comp)

if(TARGET Panda::Cuda)
    add_library(compute_cuda_kernel STATIC cuda/CudaUpdate.cu cuda/ComputeCudaBoundary.hpp ParticleData.hpp)
    set_target_properties(compute_cuda_kernel PROPERTIES
        FOLDER "Panda/Examples/Compute"
        CUDA_STANDARD 20 CUDA_STANDARD_REQUIRED ON CUDA_EXTENSIONS OFF
        CUDA_RUNTIME_LIBRARY Static
        COMPILE_WARNING_AS_ERROR "${PANDA_WARNINGS_AS_ERRORS}")
    target_include_directories(compute_cuda_kernel PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}"
        "${CMAKE_CURRENT_SOURCE_DIR}/cuda")
    target_link_libraries(compute_cuda_kernel PRIVATE CUDA::cudart_static glm::glm)
    # NVCC 13.4 misdiagnoses MSVC C++20 <compare> declarations as warning #445-D.
    if(CMAKE_CUDA_COMPILER_ID STREQUAL "NVIDIA")
        target_compile_options(compute_cuda_kernel PRIVATE -diag-suppress 445)
    endif()
    panda_enable_static_analysis(compute_cuda_kernel)
    panda_enable_format_check(compute_cuda_kernel)

    target_sources(compute_backend_demo PRIVATE cuda/CudaBackend.hpp cuda/CudaBackend.cpp)
    target_link_libraries(compute_backend_demo PRIVATE compute_cuda_kernel Panda::Cuda)
else()
    target_sources(compute_backend_demo PRIVATE cuda/CudaBackendUnavailable.cpp)
endif()
