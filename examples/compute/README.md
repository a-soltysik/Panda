# Compute: a GPU particle fountain

`compute_backend_demo` shows a continuous fountain of colored particles. Each
particle rises from one point, follows an arc under gravity, then returns to the
emitter. Its color shifts from cool to warm with age. The same scene and particle
record are used by the Vulkan and optional CUDA backends.

The main path uploads one deterministic starting state, advances the particles,
and renders procedurally from the same buffer. The Vulkan path records a
`ComputeBatch` with `setPushConstants()` and `dispatch()`, passing delta time in a
push constant. The shader bounds each invocation by the particle
count. Both modes use Panda's Vulkan renderer and the same particle draw program;
the selected backend only updates the shared buffer. The optional CUDA path keeps
external-buffer ownership and timeline handoff in its own backend. There is no
per-frame readback or CPU wait.
`ParticleData` is three ordered `vec4` fields;
its size, alignment and offsets are checked in C++ and the field order is shared
with `advance.comp`, `particles.vert` and the CUDA kernel.
The procedural vertex shader derives each particle's cool-to-warm color from its
age and corrects its billboard width with the framebuffer aspect ratio.

The CUDA path uses the Vulkan device UUID, an external buffer and a timeline
semaphore. `releaseToExternal()` returns a cycle token for
`SharedCudaBuffer::submitWork()` and `acquireFromExternal()`. Check `workResult`
after queuing the acquire, including when the callback reports an error after its
signal succeeds. If the build has no CUDA backend, `--backend cuda` prints why it
is unavailable and exits.

## Build and run without CUDA

The development presets build the Vulkan demo without requiring CUDA.

Windows:

```powershell
cmake --preset msvc-development
cmake --build --preset msvc-development --target compute_backend_demo --parallel
Push-Location .\build-msvc-development\examples\compute
.\compute_backend_demo.exe --backend vulkan
Pop-Location
```

Linux:

```sh
cmake --preset gcc-development
cmake --build --preset gcc-development --target compute_backend_demo --parallel
(cd build-gcc-development-Linux/examples/compute && ./compute_backend_demo --backend vulkan)
```

Close the window to exit. To request CUDA, build with an existing preset that
enables `PANDA_BUILD_CUDA` and a compatible CUDA Toolkit, then pass
`--backend cuda`. A successful CUDA build alone does not establish that the
selected Vulkan device supports the required interop.
