# Application-driven compute integration

Order, dependencies and status: [plan](../PLAN.md).

## Scope

Add an explicit, application-driven Vulkan compute submission path and show it beside
the optional CUDA handoff in one selectable example. Shared application code calls
`update(deltaSeconds)` once before rendering each frame; backend implementations own
their programs, buffers and synchronization. The Engine orders submitted work and
makes compute writes visible to later shader reads; it does not choose the algorithm
or call frequency.

Non-goal: No recurring Engine scheduler, task graph, kernel translation or solver
code. Core remains Vulkan-specific and `Panda::Cuda` remains CUDA-specific; the
example's small application-owned interface selects between them.

Interface: `ResourceManager::createComputeProgram` creates a compute pipeline from
SPIR-V. `ComputeManager::submitWork` records a bounded callback through
`ComputeEncoder::dispatch` and returns a `CompletionPoint`. The encoder passes bytes
to one reflected push-constant block. Named storage-buffer ranges are shared with
rendering. The CUDA example uses
`SharedCudaBuffer::submitWork` between the paired timeline wait and signal. Public
Core headers remain free of CUDA types.

Paths: `include/core/panda/`, `src/core/`, `include/cuda/panda/cuda/`, `src/cuda/`,
`cmake/`, `examples/`, tests and directly affected documentation.
Specifications: [Compute and external buffers](../../design/contracts/compute.md),
[resource lifetime](../../design/contracts/resources.md#frame-contexts-and-retirement),
[procedural instanced draws](../../design/contracts/rendering.md#procedural-instanced-draws).

## Acceptance

Demonstrate a windowed confetti example with one shared frame loop and separate,
conditionally built Vulkan and CUDA backend implementations. CPU uploads initial
particle state; the selected backend updates it once per frame using elapsed frame
time; the vertex shader reads the same storage buffer and renders the particles. A system test verifies
compute-to-shader visibility and CPU image readback.

Validate compute-program/reflected-binding errors, buffer ownership and range,
dispatch failures, asynchronous resource retention and safe Engine shutdown. Verify
that the graphics-only target builds without CUDA, CUDA absence keeps the rest of
Panda usable, compute writes are visible in the particle vertex shader, and the path
uses no CPU bounce or recurring scheduler. Keep example discovery concise and
feature-oriented.

## Current verification

Windows used CMake 4.4.2, MSVC 19.51.36260.0 and CUDA 13.4.92. Ubuntu WSL used
GCC 16, CUDA 13.4.92 and Clang 22.1.2. Ccache was active on both platforms.

- Windows `msvc-quality` build and `all_verify_interface_header_sets
  panda_format_checks` passed. The `msvc-fast` build and full CTest run reported
  zero failures across 841 cases; five skipped unavailable filesystem or memory
  type prerequisites.
- WSL `gcc-quality` build and `all_verify_interface_header_sets
  panda_format_checks` passed. `clang-cuda-analysis` passed both host and device
  passes. The `gcc-fast` build and full CTest run reported zero failures across
  841 cases; eight skipped unavailable memory type or CUDA prerequisites.
- WSL `gcc-development` with CUDA disabled built the full development graph,
  including `compute_backend_demo` through `CudaBackendUnavailable.cpp`.

Windows commands: `cmake --preset msvc-quality`,
`cmake --build --preset msvc-quality --parallel`,
`cmake --build --preset msvc-quality --target all_verify_interface_header_sets panda_format_checks --parallel`,
`cmake --preset msvc-fast`, `cmake --build --preset msvc-fast --parallel`,
`ctest --preset msvc-fast`.

WSL commands used the managed-mirror helper for `gcc-quality`,
`gcc-fast -RunTests -IncludeSystemTests` and `gcc-development`; Clang CUDA analysis used
`cmake --preset clang-cuda-analysis` and
`cmake --build --preset clang-cuda-analysis --parallel` in the mirror.

The system test `ComputeRenderingSystem.MakesStorageWritesVisibleToCameraShadersAndCpuReadback`
passed on both platforms. It also checks unsupported reflected descriptors,
foreign and invalid buffer ranges, missing dispatch/push constants, invalid
dispatch counts, released application handles and Engine shutdown with queued work.
NVCC built and linked `compute_backend_demo` on Windows and WSL. WSL Clang
CUDA host/device analysis passed. WSL CUDA interoperability cases skipped due to
unavailable CUDA support. The maintainer ran the interactive confetti example and
reported runtime and animation observations during implementation; this agent did
not independently inspect its final on-screen output.

Learning: Follow one application call from host callback through GPU submission,
handoff and the first renderer read; distinguish enqueue success from completion.
