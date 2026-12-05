# Tests and API documentation

Order, dependencies and status: [plan](../PLAN.md).

## Scope

Add ordinary/non-unity and unity build jobs, extend CTest for new engine behavior,
compile public headers in isolation, and configure useful Doxygen warnings.
Report CPU test coverage without a pass threshold: show its percentage in the
README badge and make the annotated report downloadable from CI.
Extend the existing GoogleTest/gMock, CTest and quality setup as behavior becomes available.
The [test organization](../testing.md) defines unit, integration and system boundaries.

Non-goal: No engine feature or synthetic GPU pass claim.

Interface: CMake development presets, expanded CTest coverage, API-doc configuration
and a Linux GCC coverage report.

Paths: `tests/`, `include/`, `.github/workflows/`, `cmake/`, `CMakeLists.txt`,
`CMakePresets.json`, `codecov.yml`, `docs/api/`, `docs/development/` and `README.md`.
Specifications: [Quality](../quality.md), [learning](../learning.md).

## Acceptance

Run ordinary and unity builds, header-isolation checks and documentation generation.
Demonstrate that missing public API documentation fails the documentation job.
If analyzer wiring changes, verify its failure path through the quality build.
Run instrumented CPU tests and inspect generated Panda and benchmark source coverage.
CI uploads HTML and Cobertura XML as an artifact and sends the XML to Codecov for
the badge; no minimum percentage gates the build.
Record actual local/CI results and unavailable environments.

Learning: Explain which checks catch C++ errors and which require a real GPU.

## Current evidence

Windows MSVC 19.51 with LLVM 22.1.8 and WSL GCC 16 with LLVM 22.1.2 passed complete
CUDA-enabled quality builds, clang-tidy, cppcheck, public-header isolation and
format checks. The clean builds resumed with four jobs after automatic concurrency
caused host memory pressure. Quality presets now set four jobs, and the agent workflow
runs Windows and WSL quality sequentially. Both fast presets built all production,
example, benchmark and test targets with ccache and native CUDA architecture
detection. Each platform ran all 419 cases: 416 passed and three noncoherent-memory
system cases skipped unavailable memory types. Distinct benchmark helper names
resolved a unity-build collision without changing behavior.

Both platforms passed the separate Clang CUDA host/device analysis with Toolkit
13.4.92 and explicit architecture 89. The MSVC/NVCC and GCC/NVCC builds linked
`compute_backend_demo` without executing it. Native architecture works for ordinary
builds; Clang host analysis rejects a CMake native-only code generation flag, so
the analysis preset keeps an explicit architecture. Deliberate host, device and
owned-header defects each failed CUDA analysis; restoring them passed. The toolkit
version warning stays visible while other errors fail the target. CI builds the
project once with CUDA and analyzes only CUDA in independent Linux/Windows jobs.
PR #75's ordinary builds and C++ analysis passed on Linux and Windows, but both
Clang CUDA compiler-identification steps failed because the minimal toolkit lacked
`curand_mtgp32_kernel.h`, included by Clang's CUDA runtime wrapper. Setup now
installs the cuRAND development component and changes toolkit cache keys so CI
does not restore the incomplete toolkit. The jobs retain CMake configuration logs
on failure. CMake 4.4.3 with the complete Linux LLVM 22.1.8 toolchain passed fresh
configuration locally. A device-only static assertion failed the actual clang-tidy
target after its host pass succeeded. Hosted verification of the cuRAND fix remains
pending. Local passes do not prove a CI speedup or GPU correctness. CI and presets
share the archived `.cache/ccache` directory without an arbitrary one-gigabyte
override.

The Mermaid preset checked 10 diagrams in 53 files. WSL API documentation, skill
validators and the documentation checker passed. WSL synchronization ran from
the helpers' private skill location, and ccache statistics confirmed cached
compilation on both platforms.

Local Windows MSVC 19.51 and WSL Ubuntu 26.04 GCC 16 ordinary builds passed;
both ran 38 noninteractive CTest cases. The quality configuration's CMake
`all_verify_interface_header_sets` target compiled each current public header
separately. Linux/GCC and Windows/MSVC unity builds passed for the production
libraries and window example. The GCC quality build passed its configured
warnings, clang-tidy, cppcheck and formatting checks.

WSL Doxygen 1.15 generated public API HTML with warnings treated as errors.
Temporarily removing the `version()` API comment failed the documentation build;
restoring it passed. `panda::detail` and `panda::log::detail` are excluded from
the generated API.

The Linux GCC coverage preset passed all 383 non-system tests (238 unit and 145
integration). gcovr 7.2 reported 85.7% lines (3226/3766), 90.2% functions (535/593), and 69.0% branches (2797/4053),
including
`benchmarks/src/Arguments.cpp`, `Report.cpp` and `Statistics.cpp`. This measures
CPU test paths; the Vulkan smoke path is not exercised by this coverage run.
Hosted CI uploaded the `panda-coverage` and `panda-api-docs` artifacts and passed
its Codecov upload. Codecov reported
64.61% for PR #51. The README badge targets `master`, so its published percentage
remains to be observed after merge. No GPU behavior was exercised by these checks.

The Windows `msvc-development` and WSL `gcc-development` presets reconfigured and
built with tests, CUDA, static analyzers, formatting checks and header verification
off. Each build graph has six underlying libraries or executables: GLFW, GLM,
Panda common, core and tools, and `simple_scene`. The `msvc-tests` preset still
builds and passes all 38 CPU cases; the GCC quality preset still builds its
independent public-header verification target.

The Windows Ninja CMake File API codemodel lists Panda's buildable test-profile
targets under `Panda/Libraries`, `Panda/Tests` and `Panda/Test support`.
The maintainer observed improved grouping in CLion.
`panda_cuda_adapter` is in `Panda/Libraries` in the CUDA-enabled MSVC model.
The active MinGW development profile retains public-header verification; its
CMake-generated verification targets remain at the top level of the IDE model.
