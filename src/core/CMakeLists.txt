panda_add_component(panda_core
        ALIAS Panda::Panda
        INCLUDE_DIRECTORY "${PROJECT_SOURCE_DIR}/include/core"
        SOURCES
        Panda.cpp
        Rgba8Image.cpp
        Stopwatch.cpp
        Camera.cpp
        Material.cpp
        Projection.cpp
        Transform.cpp
        geometry/Cube.cpp
        geometry/Plane.cpp
        geometry/Sphere.cpp
        Buffer.cpp
        Mesh.cpp
        ResourceId.cpp
        SceneAssetAccess.cpp
        Texture.cpp
        EnvironmentMap.cpp
        EnvironmentMapProjection.cpp
        OffscreenTarget.cpp
        ResourceManager.cpp
        GraphicsProgram.cpp
        ShaderResources.cpp
        OffscreenRenderer.cpp
        RenderFrame.cpp
        SubmissionManager.cpp
        WindowRenderer.cpp
        vulkan/external/ExternalBuffer.cpp
        vulkan/external/ExternalBufferRelease.cpp
        vulkan/external/ExternalBufferManager.cpp
        vulkan/external/ExternalBufferOwnershipTransferCommand.cpp
        vulkan/external/ExternalMemoryHandle.cpp
        vulkan/external/ExternalSemaphoreHandle.cpp
        vulkan/external/ExternalSemaphoreResource.cpp
        CompletionPoint.cpp
        UploadBatch.cpp
        ComputeBatch.cpp
        ComputeBatchImpl.cpp
        ComputeProgram.cpp
        ComputeResources.cpp
        ComputeManager.cpp
        vulkan/Engine.cpp
        vulkan/EngineCreation.cpp
        vulkan/InstanceCreation.cpp
        vulkan/DeviceSelection.cpp
        vulkan/ResourceMappings.cpp
        vulkan/external/ExternalBufferInterop.cpp
        vulkan/performance/PerformanceManager.cpp
        vulkan/performance/PerformanceManagerImpl.cpp
        vulkan/presentation/FrameExecution.cpp
        vulkan/presentation/OffscreenRenderBackend.cpp
        vulkan/presentation/ToneMappingPass.cpp
        vulkan/presentation/WindowPresentation.cpp
        vulkan/presentation/GuiOverlay.cpp
        vulkan/renderer/FrameBindings.cpp
        vulkan/renderer/DescriptorSets.cpp
        vulkan/renderer/FrameBuffers.cpp
        vulkan/renderer/FrameDescriptors.cpp
        vulkan/renderer/ApplicationShaderBindings.cpp
        vulkan/renderer/MaterialTextureBindings.cpp
        vulkan/renderer/MeshRenderer.cpp
        vulkan/renderer/MeshPipelineCache.cpp
        vulkan/renderer/ShaderReflection.cpp
        vulkan/renderer/RenderAttachments.cpp
        vulkan/renderer/RenderViewValidation.cpp
        vulkan/renderer/ShadowAtlas.cpp
        vulkan/renderer/ShadowView.cpp
        vulkan/compute/ComputeCommand.cpp
        vulkan/SubmissionQueue.cpp
        vulkan/upload/UploadBatchImpl.cpp
        vulkan/upload/UploadManager.cpp
        vulkan/upload/UploadCommand.cpp
        vulkan/upload/TextureMipGeneration.cpp
        vulkan/presentation/SwapchainGeneration.cpp
        vulkan/VulkanError.cpp
        vulkan/resources/memory/RangeAllocator.cpp
        vulkan/resources/memory/MemoryBlock.cpp
        vulkan/resources/memory/MemoryAllocation.cpp
        vulkan/resources/memory/MemoryPool.cpp
        vulkan/resources/BufferResource.cpp
        vulkan/resources/MeshLayout.cpp
        vulkan/resources/MeshResource.cpp
        vulkan/resources/TextureResource.cpp
        vulkan/resources/OffscreenTargetResource.cpp
        PUBLIC_HEADERS
        panda/Stopwatch.hpp
        panda/resources/Buffer.hpp
        panda/resources/BufferRange.hpp
        panda/compute/ComputeProgram.hpp
        panda/compute/ComputeResources.hpp
        panda/compute/ComputeManager.hpp
        panda/compute/ComputeBatch.hpp
        panda/rendering/Camera.hpp
        panda/submission/CompletionPoint.hpp
        panda/Engine.hpp
        panda/DeviceInfo.hpp
        panda/EngineOptions.hpp
        panda/geometry/Cube.hpp
        panda/geometry/Geometry.hpp
        panda/geometry/Plane.hpp
        panda/geometry/Sphere.hpp
        panda/geometry/VertexLayout.hpp
        panda/math/Projection.hpp
        panda/math/Transform.hpp
        panda/rendering/FrameResult.hpp
        panda/rendering/TextureFilteringPreset.hpp
        panda/interop/ExternalBuffer.hpp
        panda/interop/ExternalBufferManager.hpp
        panda/interop/ExternalBufferRelease.hpp
        panda/interop/ExternalMemoryHandle.hpp
        panda/interop/ExternalSemaphoreHandle.hpp
        panda/interop/ExternalTimelineValue.hpp
        panda/DeviceUuid.hpp
        panda/resources/Mesh.hpp
        panda/Panda.hpp
        panda/rendering/PerformanceManager.hpp
        panda/resources/PixelFormat.hpp
        panda/rendering/OffscreenRenderer.hpp
        panda/rendering/ReadbackRequest.hpp
        panda/resources/ResourceManager.hpp
        panda/submission/SubmissionManager.hpp
        panda/resources/Texture.hpp
        panda/resources/OffscreenTarget.hpp
        panda/image/Rgba8Image.hpp
        panda/submission/UploadBatch.hpp
        panda/vulkan/WindowSurface.hpp
        panda/vulkan/Error.hpp
        panda/rendering/WindowRenderer.hpp
        panda/rendering/RenderView.hpp
        panda/rendering/RenderFrame.hpp
        panda/rendering/SampleCount.hpp
        panda/rendering/GraphicsProgram.hpp
        panda/rendering/ShaderResources.hpp
        panda/shaders/ShaderCode.hpp
        PRIVATE_HEADERS
        EnvironmentMap.hpp
        ResourceId.hpp
        SceneAssetAccess.hpp
        vulkan/resources/SceneAssetOrigin.hpp
        vulkan/EngineCreation.hpp
        vulkan/EngineCreateInfo.hpp
        vulkan/DeviceContext.hpp
        vulkan/DeviceSelection.hpp
        vulkan/ResourceMappings.hpp
        vulkan/InstanceResources.hpp
        vulkan/InstanceCreation.hpp
        vulkan/external/ExternalBufferInterop.hpp
        vulkan/external/ExternalSemaphoreResource.hpp
        vulkan/external/ExternalBufferOwnershipTransferCommand.hpp
        vulkan/external/ScopedExternalHandle.hpp
        vulkan/performance/PerformanceManagerImpl.hpp
        vulkan/presentation/WindowPresentation.hpp
        vulkan/presentation/GuiOverlay.hpp
        vulkan/presentation/FrameExecution.hpp
        vulkan/presentation/OffscreenRenderBackend.hpp
        vulkan/presentation/ToneMappingPass.hpp
        vulkan/SubmissionQueue.hpp
        vulkan/presentation/SwapchainGeneration.hpp
        vulkan/upload/UploadBatchId.hpp
        vulkan/upload/UploadBatchImpl.hpp
        vulkan/upload/UploadCommand.hpp
        vulkan/upload/UploadManager.hpp
        vulkan/upload/UploadOperation.hpp
        vulkan/upload/TextureMipGeneration.hpp
        vulkan/VulkanError.hpp
        vulkan/VulkanHpp.hpp
        vulkan/resources/BufferResource.hpp
        vulkan/resources/memory/MemoryAllocation.hpp
        vulkan/resources/memory/MemoryBlock.hpp
        vulkan/resources/memory/MemoryPool.hpp
        vulkan/resources/memory/MemoryProperties.hpp
        vulkan/resources/MeshLayout.hpp
        vulkan/resources/MeshResource.hpp
        vulkan/resources/memory/RangeAllocator.hpp
        vulkan/resources/TextureResource.hpp
        vulkan/resources/OffscreenTargetResource.hpp
        vulkan/renderer/MeshRenderer.hpp
        vulkan/renderer/FrameBindings.hpp
        vulkan/renderer/DescriptorSets.hpp
        vulkan/renderer/FrameBuffers.hpp
        vulkan/renderer/FrameDescriptors.hpp
        vulkan/renderer/ApplicationShaderBindings.hpp
        vulkan/renderer/MaterialTextureBindings.hpp
        vulkan/renderer/MaterialTextureSlots.hpp
        vulkan/renderer/MeshPipelineCache.hpp
        vulkan/renderer/ShaderReflection.hpp
        vulkan/renderer/GraphicsProgramState.hpp
        vulkan/renderer/RenderAttachments.hpp
        vulkan/renderer/ShadowAtlas.hpp
        vulkan/renderer/ShaderData.hpp
        vulkan/renderer/RenderViewValidation.hpp
        vulkan/renderer/ShadowView.hpp
        vulkan/compute/ComputeCommand.hpp
        ComputeBatchImpl.hpp
        vulkan/compute/ComputeProgramState.hpp
        LIBRARIES PUBLIC panda_base Vulkan::Headers glm::glm)
# Let the linker reject missing symbols in tests that replace either dependency.
target_link_libraries(panda_core PRIVATE
        "$<$<NOT:$<IN_LIST:Vulkan::Vulkan,$<TARGET_PROPERTY:PANDA_TEST_REPLACEMENTS>>>:Vulkan::Vulkan>"
        "$<$<NOT:$<IN_LIST:spirv-reflect-static,$<TARGET_PROPERTY:PANDA_TEST_REPLACEMENTS>>>:spirv-reflect-static>")
target_include_directories(panda_core PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
add_library(panda_core_internal INTERFACE)
set_target_properties(panda_core_internal PROPERTIES FOLDER "Panda/Internal")
target_include_directories(panda_core_internal INTERFACE "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(panda_core_internal INTERFACE panda_base_internal)
target_link_libraries(panda_core PRIVATE panda_base_internal)
panda_add_builtin_shaders(panda_core)

target_link_libraries(panda_core PUBLIC panda_imgui_core)
target_compile_definitions(panda_core PRIVATE PANDA_HAS_IMGUI=1)

if (PANDA_BUILD_CUDA)
    # Supply DeviceUuid headers without Core's C++23 requirement to the CUDA 20 adapter.
    add_library(panda_core_cuda_adapter_api INTERFACE)
    set_target_properties(panda_core_cuda_adapter_api PROPERTIES FOLDER "Panda/Internal")
    target_include_directories(panda_core_cuda_adapter_api INTERFACE "${PROJECT_SOURCE_DIR}/include/core")
    target_link_libraries(panda_core_cuda_adapter_api INTERFACE Vulkan::Headers)
endif ()

set_target_properties(panda_core PROPERTIES OUTPUT_NAME panda)
target_compile_definitions(panda_core PRIVATE PANDA_VERSION_TEXT="${PROJECT_VERSION}")
panda_configure_vulkan_internal(panda_core)
