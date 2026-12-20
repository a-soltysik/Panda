# Code and verification quality

These rules apply to changes across the project.
The [package specification](../design/package-and-toolchain.md) owns dependency and
platform boundaries.
The [project conventions](conventions.md) own maintainer preferences for code style
and organization beyond the checked-in formatter.

## Readable modern C++

- Use C++23 for engine code and the agreed C++20 CUDA boundary. Prefer standard
  value types and algorithms over bespoke containers, result types or frameworks.
  Use concepts, ranges and templates when they clarify a real requirement.
- Express ownership with RAII and values. Prefer unique ownership; use shared
  ownership only for genuinely shared lifetimes. Borrow with references, `span`
  or `string_view` where suitable, and make the lifetime obligation explicit.
  Avoid dangling views, hidden copies and allocation on steady-state GPU paths.
- Keep functions and interfaces focused, const-correct and explicit about errors.
  Use `constexpr` for meaningful compile-time use, not decoration; its definition
  must be visible to callers that need constant evaluation. Use `noexcept` only
  when the behavior supports it and `[[nodiscard]]` for results callers must inspect.
- Follow the [error contract](../design/contracts/resources.md#errors):
  `std::expected` for recoverable failure, `std::optional` for ordinary absence,
  and checked diagnostics in release builds. Catch dependency exceptions at adapters;
  do not disable exceptions globally when those adapters need them.
- Keep headers self-contained, include what is used and minimize public dependencies.
  Prefer simple composition to inheritance or abstraction without a current use.
- Inspect recoverable errors unless ignoring them is justified.
- Follow the checked-in formatter and project conventions. Do not change project
  style during unrelated work.
  Keep private paths and task bookkeeping out of production code.

Review correctness and clarity even when analyzers pass. Modern language features
and a large warning list do not by themselves make a good design.

## Use references with judgment

Start with existing Panda code and relevant examples. Check each idea against the
current contract and current upstream API/tool documentation.

Keep sound naming, encapsulation and implementation patterns. Reject global build
setting leakage, broad analyzer suppressions, stale dependency selections and
unproved GPU lifetime/barrier assumptions. Prefer an established support library
within the approved dependency set over a home-grown replacement. Explain a useful
deviation briefly next to its owning configuration or design.

## Reproducible CMake

With `CMAKE_EXPORT_COMPILE_COMMANDS=ON`, a top-level out-of-source Ninja
build exposes its `compile_commands.json` at the checkout root. Configuration
links to the selected build directory where supported. Otherwise the default
build copies the database. Build the `panda_compile_commands` target alone
to refresh that copy without compiling. The root file is generated output
and can be replaced when switching presets.

Use target-scoped language features, include paths, definitions and dependencies.
Keep warnings, analysis and hardening private to Panda targets, including its tests;
do not impose them on consumers or third-party code. Use CMake functions for reusable
local setup, options for user-facing switches and presets for supported workflows.
GNU C++ targets enable `_GLIBCXX_ASSERTIONS`, and MSVC targets enable
`_MSVC_STL_HARDENING=1`. These ABI-independent library checks keep container
indexing non-throwing; do not replace it with `at()` solely to appease static analysis.
Normal development and CI should not depend on undocumented terminal overrides.
Owned libraries, tests, support, examples and documentation use CMake `FOLDER`
metadata for IDE organization. Dependency targets retain their upstream metadata.
Folder metadata does not change the build graph or test selection.
When public-header verification is enabled, CMake-generated
`*_verify_interface_header_sets` and aggregate targets remain outside these
folders; CMake creates them after project code can assign target properties.

Enable optional features only when implemented. CUDA off means no CUDA language,
toolkit discovery, headers or link dependencies. Development defaults and dependency
pins follow the package specification. Check current upstream releases when selecting
a dependency; pin the chosen compatible release by its version tag.
Do not fetch a moving latest revision on every build or inherit legacy versions blindly.

Require an ordinary non-unity build and compile public headers in isolation. Analyze
ordinary translation units with their real compiler arguments or compilation database.
Keep unity as a separate build check; it can hide missing includes and is not proof
of ODR correctness. Use one exact supported toolchain per preset/environment and
record compiler, standard library and SDK compatibility through actual probes.
The development presets build production libraries and the window example with
tests off; dedicated test and quality presets enable test targets. The `gcc-unity`
and `msvc-unity` presets build production libraries and the window
example with tests off, so archive-member substitution does not force separate
translation units. Component public header sets use CMake's
`all_verify_interface_header_sets` target when `PANDA_VERIFY_PUBLIC_HEADERS=ON`.
Only quality presets enable these extra targets by default. Quality CI builds the
aggregate after ordinary targets to compile each public header independently with
its component's usage requirements.

The `gcc-fast` and `msvc-fast` presets build the complete project with tools,
examples, benchmarks, tests and CUDA, using ccache and requesting unity where
target rules permit it. Their CTest presets run the whole suite, including system
tests. Quality presets enable the same features with ordinary translation units,
analysis, format checks and public-header verification. These presets share
`local-base` for ccache and native CUDA architecture detection. CUDA analysis and
CI use architecture 89 to work without a GPU; explicit architecture also avoids
CMake's native-only code generation flags in Clang's host analysis pass. Each platform uses a fast
tree and a quality tree; the Clang CUDA analysis configuration is nested in the
quality tree. MSVC fast and quality builds use embedded debug information for
caching. CPU-only test and development presets retain their separate scope.
Quality build presets leave worker count unset, allowing Ninja to use its default
parallelism. Run local Windows and WSL quality builds sequentially, without another
build running.

## Effective quality checks

Strong compiler warnings, clang-tidy, cppcheck and formatting form the foundation.
Cover Panda sources, tests and owned headers through CMake target manifests, excluding
third-party and reference trees. Component manifests name public and private headers;
test and mock targets name their owned headers. Group formatting checks by the CMake
directory that declares the target, deduplicating files within each group. Verify
header diagnostic filters: an analyzer parsing a header does not mean its findings
are reported. Keep analyzer invocation and file selection in CMake rather than
duplicating them in scripts.

`.clang-tidy` owns the checks, diagnostic severity and inclusion filter for headers
under `include/`, `src/`, `tests/` and `examples/`. CMake configures the tools privately
for owned targets, excludes `_deps/`, and supplies compiler compatibility
arguments. Dependencies use system includes; system-header diagnostics remain disabled.
MSVC analysis uses the Windows MSVC target and the configured exception mode,
including when the installed LLVM tools default to MinGW. cppcheck's command-line
settings stay in CMake because `.clang-tidy` does not configure cppcheck.

Pin compatible tool versions in CI and use the same configuration locally.
Allow compatible local patch versions; a CI pin is not an exact-version build gate.
Check actual preset inheritance and overrides. When establishing or changing a check,
use a temporary deliberate violation to prove the real quality build rejects it;
include source and header coverage where relevant, then remove the violation.
A successful invocation or a printed warning is insufficient evidence of enforcement.

Keep suppressions narrow and justified. Fix tool invocation/parsing failures rather
than globally hiding internal errors or whole categories. Do not weaken requirements,
change expected results or exclude code merely to make checks pass.

The root configuration excludes `cppcoreguidelines-avoid-const-or-ref-data-members`.
Panda uses direct reference members in short-lived request aggregates to express
required borrowed dependencies; those aggregates are initialized and passed, not
reassigned.

Test sources, mocks and support headers inherit the root clang-tidy configuration
through `tests/.clang-tidy`, which disables the two magic-number checks,
`bugprone-unchecked-optional-access` and
`cppcoreguidelines-non-private-member-variables-in-classes` /
`misc-non-private-member-variables-in-classes`. Numeric fixtures and expected
values do not need production-style named constants; GoogleTest fixtures may expose
mock fields to their generated subclasses. GoogleTest `ASSERT_*` checks guard
optional accesses in tests; other checks remain enabled.
The test config uses explicit function-size limits for fixture and Vulkan mock setup:
60 statements, 45 lines, 15 branches, six parameters and three nesting levels. These
limits remain errors, and nesting is held to the production limit.

## Continuous integration

[Quality](../../.github/workflows/quality.yml) has an independent
`Mermaid syntax` job using the `docs-checks` CMake/Ninja preset, without compiler,
Vulkan SDK or GPU setup. It builds `panda_check_diagrams`, which runs the pinned
`@mermaid-lint/cli` package pinned in `tools/documentation/` on maintained Markdown, including fenced
Markdown templates. Syntax errors fail the job with
file/line diagnostics. See
the [functional documentation conventions](functional-documentation.md#maintenance-and-review)
for scope, local commands and the distinction between parsing, rendering and
technical correctness.

[Tests](../../.github/workflows/tests.yml) owns ordinary builds with warnings as
errors and runtime tests. Quality does not repeat those builds. Its Linux/GCC and
Windows/MSVC C++ jobs use `gcc-quality-ci` and `msvc-quality-ci` to run static
analysis, verify public headers independently and check formatting. These jobs and
the complete test variants configure the same target graph with CUDA, examples,
benchmarks and tests; `ci-base` selects explicit CUDA architecture 89.

The quality CI presets enable `PANDA_SEPARATE_STATIC_ANALYSIS`; their jobs select
`panda_static_analysis` instead of the default build target. CMake creates checks
from owned target source lists. Both tools read the real `compile_commands.json`;
Cppcheck filters it to each owned C++ source. Sources shared by targets are
scheduled once, retaining their database configurations. Analysis needs
configuration and dependency headers, without building Panda objects or linking
executables. Clang-tidy and Cppcheck run sequentially for each source. Analyzer
failures fail Quality independently of compilation and test failures in Tests.

Local quality presets retain integrated analysis through `CXX_CLANG_TIDY` and
`CXX_CPPCHECK`. Analyzer options and source selection are owned by CMake in both
modes; no CI script duplicates them. CUDA translation units retain their separate
host and device analysis path.

Independent Linux and Windows CUDA analysis jobs run alongside C++ quality, with
no job dependency. They use a separate Clang CUDA configuration of the same target graph:
`cmake --preset clang-cuda-analysis` followed by
`cmake --build --preset clang-cuda-analysis` on Linux; Windows uses the
`clang-cuda-analysis-windows` preset. Its build preset selects only
`panda_cuda_analysis`, without rebuilding or analyzing the C++ project again.
Only these jobs select Clang as the compiler; C++ quality retains GCC or MSVC.
Failed CUDA jobs upload CMake's configuration log for compiler-probe diagnostics.
The CUDA analysis setup installs cuRAND development headers because Clang's CUDA
runtime wrapper includes `curand_mtgp32_kernel.h` during compiler identification.
CMake's CUDA compiler check compiles a probe but does not run a project kernel or
require a GPU. The analysis preset sets `--cuda-host-only` as the default CUDA
compilation mode; each clang-tidy command explicitly selects its host or device
pass, so the device pass remains enabled.
clang-tidy reads Clang's compilation database in explicit host and device passes.
CUDA translation units and their owned headers use clang-tidy only. cppcheck is
reserved for ordinary C++ translation units; no CUDA
suppression, manual include/definition forwarding or compiler argument adapter is
needed. No source targets are cloned. Host-side CUDA/Vulkan coordination in `.cpp`
continues to receive both analyzers.

CI selects LLVM 22 and CUDA 13.4.92, including the cuRAND development component
required by Clang's CUDA compiler. The probed compatibility exception leaves
`clang-diagnostic-unknown-cuda-version` visible without making it fatal. Other CUDA
compiler warnings and clang-tidy errors still fail analysis. The CUDA analysis preset
declares this exception in `CMAKE_CUDA_FLAGS` and `PANDA_CUDA_CLANG_TIDY_OPTIONS`,
inherited on Windows.
Review these options when changing the pinned toolchain; the analysis helper does
not detect versions or choose compatibility exceptions. Assimp 6.0.6 is fetched
with `ASSIMP_WARNINGS_AS_ERRORS=OFF` so its own warnings do not block Panda builds.
Panda targets keep warnings as errors. Toolkit files are cached separately per OS.
When formatting is enabled, CTest registers one `format`-labeled check per source
directory. Test presets disable formatting; quality presets enable it.
[Tests](../../.github/workflows/tests.yml) runs unit and integration cases on
Linux/GCC, Linux/Clang and Windows/MSVC, plus separate Linux ASan/UBSan and Windows
ASan builds. The Linux/GCC and Windows/MSVC CUDA variants use `gcc-tests-ci` and
`msvc-tests-ci`: they compile the complete project with warnings as errors, including
examples and benchmarks, then run the CPU suite including CUDA availability and
benchmark cases. The CUDA example is built and linked, never executed; no GPU is
required. CUDA-off variants remain independent of the Toolkit. Runtime presets disable static
analysis and formatting to keep those results in the quality workflow.
Native-display scenarios remain explicit local
system tests; hosted jobs do not claim native-window or rendering evidence.
Quality also builds unity configurations on Linux/GCC and Windows/MSVC, verifies
public headers independently in ordinary quality configurations, and generates
downloadable API HTML. Tests runs a separate Linux/GCC CPU coverage job, including
benchmark unit tests, and uploads the report to Codecov.

Both workflows run for pull requests targeting `master` and pushes to `master`.
Feature-branch pushes do not start a second run alongside the pull request.

The C++ jobs use the small [setup action](../../.github/actions/setup/action.yml)
and matching CMake configure/build/test presets. The setup action owns the GCC
and LLVM major versions (`gcc-version` and `llvm-version` defaults). Workflow
matrices select only compiler families. Clang, clang-tidy and clang-format share
the LLVM version. Patch versions follow the installer repositories; CI logs the
installed analysis tool versions. MSVC uses the runner's installed toolchain.
Jobs build their own dependencies
and executables; build directories and target outputs are not shared between jobs.
CI installs ccache through setup-cpp and uses it through CMake's compiler launcher.
Assimp's global compiler and linker launchers are disabled to keep compilation
under Panda's launcher configuration.
CI and local presets use `.cache/ccache`, which the setup action restores, saves
and reports; preset environment settings must not redirect compilation outside
the archived directory.
It saves compiler outputs in separate caches keyed by runner OS, compiler and build
configuration and the setup action hash. MSVC CI uses
embedded `/Z7` debug information, which retains symbols and allows those compilations
to be cached. CI hashes compiler binary contents to tolerate timestamp changes
between runners. Jobs print the cache configuration and reset statistics after
restoration, then report detailed statistics after their checks. These entries are
compiler results, not reusable build trees; ccache validates compiler inputs and
options before returning an output. CPM sources and its versioned script persist in
`.cache/cpm`; `actions/cache` restores them using an OS/dependency-definition key and
an OS fallback. CPM still resolves each package from its requested arguments, so
older restored sources do not replace newly pinned dependencies. TSan and MSan are
not hosted jobs until their environments are verified.

## Stack trace support

`PANDA_ENABLE_STACKTRACE` defaults to ON. Configuration checks actual C++23
compilation and linkage of `std::stacktrace`; if needed with GNU/Clang it checks
`stdc++exp`, then propagates that link requirement from the embedded common code.
An unsupported library produces an actionable error rather than silently omitting
traces. Set the option to OFF to build without the feature. No Boost dependency or
exception-interception hooks are introduced. The [error contract](../design/contracts/resources.md#errors)
owns capture timing, failure behavior and limits.

## CPU sanitizers

The `PANDA_ENABLE_SANITIZER_*` options are independent `ON/OFF` switches, visible
in `ccmake`, and default to OFF:

| Suffix               | Purpose                                          | Configured toolchains                          |
|----------------------|--------------------------------------------------|------------------------------------------------|
| `ADDRESS`            | Invalid memory access and lifetime errors        | GCC/Clang with an available runtime; MSVC ASan |
| `UNDEFINED_BEHAVIOR` | Undefined behavior, including invalid arithmetic | GCC/Clang                                      |
| `THREAD`             | Data races                                       | Linux GCC/Clang                                |
| `MEMORY`             | Uninitialized reads                              | Linux Clang with an instrumented C++ toolchain |
| `LEAK`               | Standalone leak detection                        | Linux GCC/Clang                                |

ASan and UBSan can run together. TSan and MSan need separate builds from ASan,
LSan and each other; incompatible selections fail configuration. UBSan can accompany
those other modes. On Linux, ASan already includes leak detection by default;
`LEAK=OFF` does not disable that integrated check. Explicit LSan is useful for
a separate leak-only build. These compiler capabilities are documented by
[GCC](https://gcc.gnu.org/onlinedocs/gcc/Instrumentation-Options.html) and
[LLVM](https://clang.llvm.org/docs/AddressSanitizer.html).

Sanitizer flags apply to Panda code, test code and source-built dependencies. Compiler
instrumentation stays private; runtime link options propagate from static libraries
to the final application. Parent-provided imported libraries cannot be recompiled
here and must already be compatible. In particular, MSVC ASan requires matching
[STL annotations](https://learn.microsoft.com/en-us/cpp/sanitizers/error-container-overflow);
Panda does not disable these checks to allow mixed libraries.

The matching configure/build/test presets are `gcc-sanitizers` (Linux ASan + UBSan),
`gcc-thread-sanitizer` (Linux TSan) and `msvc-sanitizers` (Windows ASan). They retain
warnings-as-errors, while static analyzers and formatting run in the separate
quality presets. Their tests exclude native-display system scenarios.
MSVC uses `RelWithDebInfo` to avoid incompatible `/RTC` checks, uses `/Z7` for
embedded debug information, and disables incremental linking on instrumented
targets. Its ASan runtime DLL is copied next to owned executables, including before
GoogleTest discovery, so later CTest runs work from ordinary PowerShell. Other MSVC
configurations must also avoid `/RTC` and `/ZI`.
[MSVC compatibility](https://learn.microsoft.com/en-us/cpp/sanitizers/asan-known-issues).

MSan is an advanced toolchain configuration, not a ready preset. It requires
instrumentation of dependencies and the C++ standard library; a successful compiler
and runtime link probe cannot establish that compatibility. Supply the instrumented
toolchain externally; Panda rebuilds its source dependencies with the selected
flags, but does not build a replacement standard library or suppress findings from
an incompatible one. [MemorySanitizer requirements](https://clang.llvm.org/docs/MemorySanitizer.html).

Each sanitizer configuration probes compilation and runtime linkage before dependency
discovery. Run the existing Panda tests with instrumentation; do not maintain tests
of the sanitizer implementations themselves. A temporary defect can verify new
build wiring once and must be removed afterward. Sanitizers are development checks
and remain outside performance runs.

## Tests and evidence

Use the GoogleTest/gMock and CTest setup described in [test organization](testing.md).
Test observable contracts,
boundaries and failure cases: each case should detect a plausible defect, not repeat
an implementation assertion. Do not write a custom test framework or synthetic
projects merely to inspect CMake variables. Validate consumption through a real
application as the renderer becomes available.

| Check                                | What it establishes                                                               |
|--------------------------------------|-----------------------------------------------------------------------------------|
| CPU tests and appropriate sanitizers | Algorithms, state transitions, error paths and host lifetimes                     |
| Compile and package checks           | Header isolation, ordinary/unity builds and language/dependency boundaries        |
| Shader/ABI checks                    | Reflected offsets, strides, supported interfaces and rejection of invalid layouts |
| Vulkan/CUDA tests                    | Actual device behavior, synchronization, retirement and failure handling          |
| Visual inspection and benchmarks     | Image behavior and performance under recorded effective settings                  |

Use Vulkan validation, including synchronization validation, and Compute Sanitizer
where applicable. Keep diagnostic overhead out of performance baselines. A screenshot
or CPU test cannot establish cross-API safety. Record GPU/environment skips separately
from passes; run Windows and Linux checks where the supported device path requires both.

### Contract-specific evidence

The design contracts own product guarantees. This section owns recurring checks; record
actual commands, environment, passes and skips with the change or CI history.

- **Resources:** Check allocator alignment, overflow, reuse and failure without Vulkan.
  Exercise resource publication and retirement with in-flight work, uploads, resize
  and teardown. Validate real memory types, noncoherent atom handling, dedicated
  allocation and swapchain recovery on supported devices.
- **Rendering:** Check reflected host/shader offsets, strides and rejection paths.
  Exercise `tests/cases/system/OffscreenRendering.cpp`; inspect captures for color
  space, materials, alpha/shadow agreement, environment lighting and supported
  sample/format fallbacks. Measure GPU draw/submission behavior when changing
  procedural rendering. For procedural sphere projection changes, compare to a
  tessellated reference across off-axis, near-plane and camera-inside cases; inspect
  enlarged silhouettes and measure depth cost.
- **Scene and files:** Check stale/cross-scene handles, identity, transforms and
  failure atomicity. Exercise `tests/cases/system/SceneRendering.cpp` and
  `tests/cases/system/SceneFileIO.cpp` for snapshots, material references, import,
  round trips and save failures.
- **Compute:** Check dispatch validation and Vulkan producer-to-renderer visibility in
  `tests/cases/system/ComputeRendering.cpp`. Prove external Vulkan/CUDA ownership and
  timeline ordering on supported hardware; CPU tests and CUDA runtime mocks do not
  establish device interoperability.
- **Physics:** Keep solver checks independent of Vulkan. Cover supported shape pairs,
  forces/impulses, fixed-step remainder and backlog, callback failure, contact
  ordering, `SceneBinding` limits and the high-speed tunneling case.

Small maintenance scripts need execution after a change, not standalone test suites.
This exception does not apply to engine algorithms or shader/GPU behavior.

## Public API and examples

Use Doxygen at public declarations (`@brief`, `@param`, `@return` as relevant).
Explain ownership, borrowing lifetime, units, thread/update phase, defaults, errors,
allocation, blocking and device requirements where they matter. Distinguish enqueued
from completed work. Avoid comments that merely translate the function name.

Keep guides and rationale in Markdown; generated API pages are build artifacts.
Enforce useful Doxygen warnings through the documentation harness and compile public
examples. Performance evidence follows [benchmarking](benchmarking.md).
Introductory examples show one capability through a clear setup and application
loop. Use `panda::expect` for essential operations so the flow stays linear;
failed expectations report context and abort even in Release, without stack
unwinding. Use `shouldBe` only when a warning and a checked boolean suffice.
Keep deliberate recovery branches for optional capabilities. Put
error propagation, recovery and detailed diagnostics in the dedicated
[diagnostics use case](../use-cases/configure-diagnostics.md). Allocation-free fatal reporting
belongs in the engine diagnostics, not in a generic example exception handler.
`PANDA_BUILD_DOCS=ON` adds `panda_docs`. `docs/api/CMakeLists.txt` collects header
sets from `panda_base`, `panda_core`, `panda_scene`, `panda_tools` and `panda_cuda`
when those targets are enabled. The `gcc-docs` preset enables Engine and Scene, so
its Doxygen input is Base, Core and Scene; it does not require Window or CUDA.
Doxygen warnings for undocumented members and documentation errors fail the target.
Generated HTML stays in the build directory, and internal `detail` namespaces are
excluded from API documentation.
Quality CI makes the HTML available as the `panda-api-docs` downloadable artifact.

`gcc-coverage` instruments Panda and `panda-bench` with GCC coverage flags and runs
the noninteractive CPU selection, including mocked benchmark orchestration tests.
The Linux coverage job uses `gcc-coverage-all` to run every registered CTest case
under Xvfb with Mesa lavapipe, including native window and Vulkan system cases. It
also runs a one-second `panda-bench` profile with lavapipe, exercising the CLI and
public Vulkan frame path in software. These runs collect source coverage; their
timings are not performance evidence. Build the
`panda_coverage_report` target to report production `src/` and `benchmarks/src/`
lines and branches exercised by both checks. The target writes detailed HTML and Cobertura XML to the build directory's
`coverage/` subdirectory. The report excludes exception-only
branches generated by GCC with `--exclude-throw-branches`; these represent implicit
stack-unwinding arcs rather than explicit source decisions. Other source branches,
including error returns, remain in the report. CI stores HTML and Cobertura XML as a
downloadable artifact and uploads the XML to Codecov for pull-request coverage
comments and the README badge on `master`. Coverage has no pass threshold; it is
evidence about tested CPU paths, not proof of GPU behavior or unsupported environments.
`codecov.yml` disables Codecov's project and patch status checks so they do not
introduce coverage gates outside CI.

References: [CMake target features](https://cmake.org/cmake/help/latest/command/target_compile_features.html),
[gcovr branch coverage](https://gcovr.com/en/7.2/faq.html),
[clang-tidy](https://clang.llvm.org/extra/clang-tidy/),
[Vulkan validation](https://docs.vulkan.org/guide/latest/validation_overview.html),
[Compute Sanitizer](https://docs.nvidia.com/compute-sanitizer/ComputeSanitizer/index.html),
[Doxygen](https://www.doxygen.nl/manual/config.html).
