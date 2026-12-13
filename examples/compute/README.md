# Compute before render

`compute_backend_demo` shows a live confetti burst in a window. The CPU uploads
particle positions, velocities and colors once. The selected backend updates that
buffer before each frame, and the vertex shader draws colored squares from it.
Close the window to exit.

The common example owns the window, scene and frame loop through the same
`getBuffer()` and `update(deltaSeconds)` interface. It updates once per frame using
elapsed frame time, so particles are already in motion on the first frame.
`vulkan/VulkanBackend.*` and `cuda/CudaBackend.*` contain backend-specific buffer
creation, update and synchronization. Vulkan passes elapsed time as a push constant;
CUDA passes it to the kernel. CMake includes CUDA code only when `Panda::Cuda` is
available. The compute system test separately verifies shader visibility and CPU
image readback.

The fast-preset commands below enable `Panda::Cuda` and compile its CUDA20 kernel,
so they require a compatible CUDA Toolkit and NVCC. Use the development preset for
a Vulkan-only build; it leaves CUDA disabled.

## Windows

```powershell
cmake --preset msvc-fast
cmake --build --preset msvc-fast --target compute_backend_demo --parallel
.\build-msvc-fast\examples\compute\compute_backend_demo.exe --backend vulkan
```

When CUDA support and matching Vulkan/CUDA interop are available, use
`compute_backend_demo.exe --backend cuda` to select the CUDA implementation.

## Linux

```sh
cmake --preset gcc-fast
cmake --build --preset gcc-fast --target compute_backend_demo --parallel
./build-gcc-fast-Linux/examples/compute/compute_backend_demo --backend vulkan
```

When CUDA support and matching Vulkan/CUDA interop are available, use
`compute_backend_demo --backend cuda` to select the CUDA implementation.
