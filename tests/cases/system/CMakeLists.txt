if(TARGET Panda::Window)
    if(PANDA_BUILD_BENCHMARKS)
        panda_add_test(panda_system_benchmark_reference system
            SOURCES BenchmarkReference.cpp
                "${PROJECT_SOURCE_DIR}/benchmarks/src/VulkanSmokeRunBackend.cpp"
                "${PROJECT_SOURCE_DIR}/benchmarks/src/ParticleScene.cpp"
                "${PROJECT_SOURCE_DIR}/benchmarks/src/ReferenceGeometry.cpp"
            INCLUDE_DIRECTORIES "${PROJECT_SOURCE_DIR}/benchmarks/src"
            LIBRARIES Panda::Panda Panda::Tools Panda::Window)
        panda_add_shaders(panda_system_benchmark_reference
            NAMESPACE demo::particle_shader
            SOURCE_ROOT "${PROJECT_SOURCE_DIR}/benchmarks/shaders/gpu_particles"
            SOURCES particle.vert particle.frag)
    endif()
    panda_add_test(panda_system_application_startup system
        SOURCES ApplicationStartup.cpp
        HEADERS "${PROJECT_SOURCE_DIR}/tests/support/GlfwTestSupport.hpp"
        LIBRARIES Panda::Window PandaTest::Support glfw)

    panda_add_test(panda_system_window_rendering system
        SOURCES WindowRendering.cpp
        HEADERS "${PROJECT_SOURCE_DIR}/tests/support/EnvironmentLighting.hpp"
                "${PROJECT_SOURCE_DIR}/tests/support/GlfwTestSupport.hpp"
                "${PROJECT_SOURCE_DIR}/tests/support/RenderingTestSupport.hpp"
                "${PROJECT_SOURCE_DIR}/tests/support/TestGeometry.hpp"
        LIBRARIES Panda::Window PandaTest::Support PandaTest::LogCapture PandaTest::RenderingSupport glfw)
endif()
if(TARGET Panda::Panda)
    panda_add_test(panda_system_vulkan_engine system
        SOURCES VulkanEngine.cpp
        LIBRARIES Panda::Panda Vulkan::Headers)

    panda_add_test(panda_system_offscreen_rendering system
        VULKAN_INTERNAL
        SOURCES OffscreenRendering.cpp
        HEADERS "${PROJECT_SOURCE_DIR}/tests/support/EnvironmentLighting.hpp"
                "${PROJECT_SOURCE_DIR}/tests/support/RenderingTestSupport.hpp"
        LIBRARIES Panda::Panda PandaTest::LogCapture PandaTest::RenderingSupport)

    panda_add_test(panda_system_compute system
        SOURCES ComputeRendering.cpp
        LIBRARIES Panda::Panda)
    panda_add_shaders(panda_system_compute
        NAMESPACE test::compute_shader
        SOURCES fixtures/shaders/compute_write.comp fixtures/shaders/compute_invalid_sampler.comp
                fixtures/shaders/compute_read.vert
                fixtures/shaders/compute_read.frag)

    panda_add_test(panda_system_headless_rendering system
        SOURCES HeadlessRendering.cpp
        HEADERS "${PROJECT_SOURCE_DIR}/tests/support/RenderingTestSupport.hpp"
                "${PROJECT_SOURCE_DIR}/tests/support/TestGeometry.hpp"
        LIBRARIES Panda::Panda PandaTest::Support PandaTest::LogCapture PandaTest::RenderingSupport)
    panda_add_shaders(panda_system_offscreen_rendering
        NAMESPACE test::application_shader
        SOURCES fixtures/shaders/application_resources.vert fixtures/shaders/application_resources.frag
                fixtures/shaders/application_shadow.vert fixtures/shaders/procedural_resources.vert
                fixtures/shaders/procedural_resources.frag fixtures/shaders/procedural_resources_shadow.vert
                fixtures/shaders/application_texture.vert fixtures/shaders/application_texture.frag
                fixtures/shaders/application_texture_reloaded.frag
                fixtures/shaders/application_texture_incompatible.frag)

    panda_add_test(panda_system_buffer system
        SOURCES Buffer.cpp
        LIBRARIES Panda::Panda PandaTest::Support PandaTest::LogCapture)

    panda_add_test(panda_system_external_buffer system
        SOURCES ExternalBuffer.cpp
        LIBRARIES Panda::Panda)

    panda_add_test(panda_system_texture system
        SOURCES Texture.cpp
        LIBRARIES Panda::Panda PandaTest::Support PandaTest::LogCapture)

    panda_add_test(panda_system_mesh system
        SOURCES Mesh.cpp
        HEADERS "${PROJECT_SOURCE_DIR}/tests/support/TestGeometry.hpp"
        LIBRARIES Panda::Panda PandaTest::Support PandaTest::LogCapture)

    panda_add_test(panda_system_upload system
        VULKAN_INTERNAL
        SOURCES Upload.cpp VulkanBufferReadback.cpp
        HEADERS VulkanBufferReadback.hpp
        LIBRARIES Panda::Panda PandaTest::Support PandaTest::LogCapture)

    panda_add_test(panda_system_memory_allocation system
        VULKAN_INTERNAL
        INCLUDE_DIRECTORIES "${PROJECT_SOURCE_DIR}/src/core/vulkan/resources"
        SOURCES MemoryAllocation.cpp
        LIBRARIES Panda::Panda Vulkan::Headers)
endif()

if(TARGET Panda::Import)
    panda_add_test(panda_system_environment system
        SOURCES EnvironmentLoading.cpp
        LIBRARIES Panda::Import PandaTest::Support PandaTest::LogCapture PandaTest::TemporaryDirectory)
endif()

if(TARGET Panda::Scene)
    panda_add_test(panda_system_scene system
        INCLUDE_DIRECTORIES "${PROJECT_SOURCE_DIR}/src/scene"
        SOURCES SceneRendering.cpp
        HEADERS "${PROJECT_SOURCE_DIR}/tests/support/EnvironmentLighting.hpp"
                "${PROJECT_SOURCE_DIR}/tests/support/RenderingTestSupport.hpp"
                "${PROJECT_SOURCE_DIR}/tests/support/TestGeometry.hpp"
        LIBRARIES Panda::Scene Panda::Tools PandaTest::Support PandaTest::LogCapture PandaTest::RenderingSupport)
    panda_add_shaders(panda_system_scene
        NAMESPACE test::application_shader
        SOURCES fixtures/shaders/application_resources.vert fixtures/shaders/application_resources.frag)
endif()

if(TARGET Panda::SceneFileIO)
    panda_add_test(panda_system_scene_file_io system
        VULKAN_INTERNAL
        SOURCES SceneFileIO.cpp
        HEADERS "${PROJECT_SOURCE_DIR}/tests/support/RenderingTestSupport.hpp"
        LIBRARIES Panda::SceneFileIO Panda::Import PandaTest::TemporaryDirectory PandaTest::LogCapture
                  PandaTest::RenderingSupport)
endif()

if(TARGET Panda::Cuda)
    panda_add_test(panda_system_external_buffer_handoff system
        TIMEOUT 30
        VULKAN_INTERNAL
        SOURCES ExternalBufferHandoff.cpp VulkanBufferReadback.cpp
        HEADERS VulkanBufferReadback.hpp
        LIBRARIES Panda::Cuda PandaTest::LogCapture)

    panda_add_test(panda_system_external_buffer_cuda system
        SOURCES ExternalBufferCuda.cpp
        LIBRARIES Panda::Panda Panda::Cuda
        MOCKS PandaTest::CudaRuntimeMock)
endif()
