# Buffer allocation example

`buffer_allocation` creates a headless Engine with `Engine::create()` and a 4096-byte device-local storage
buffer, copies four integer values into an upload batch, submits the copy and
waits for its completion point before closing through RAII.
The buffer's scope ends before the Engine's scope. Requires
Vulkan 1.3 and the Khronos validation layer; no display or CUDA toolkit is needed.

`BufferMemory::Upload` and `Readback` select host-visible memory; they do not
expose a mapper or grant permission to access memory used by the GPU.

The example adds a `StreamSink` to `std::clog` before creating the Engine. The
logger starts with no sinks, so applications choose where engine logs are written.

Essential operations use `panda::expect`: a failed operation aborts with context,
including in Release builds. Normal shutdown uses RAII; abort does not unwind
local objects. See [error handling](../error_handling/README.md) for recovery,
error propagation and detailed diagnostics.

Windows:

```powershell
cmake --preset msvc-development
cmake --build --preset msvc-development --target buffer_allocation --parallel
.\build-msvc-development\examples\buffer_allocation\buffer_allocation.exe
```

Linux:

```sh
cmake --preset gcc-development
cmake --build --preset gcc-development --target buffer_allocation --parallel
./build-gcc-development-Linux/examples/buffer_allocation/buffer_allocation
```
