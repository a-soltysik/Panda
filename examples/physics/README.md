# CPU physics prototype

`physics_demo` shows a clock-style pendulum hammer built from a box handle and head.
It swings through a pool of 48 colored dynamic spheres and pushes them toward a
static end stop. The high-speed tunneling edge case is covered by a CPU unit test.
`PhysicsWorld` advances one fixed CPU step at a time. A `FixedStepAccumulator`
uses elapsed `steady_clock` seconds to run up to five steps per frame, retaining
fractional time and backlog. At 1000 FPS most render frames do not advance physics;
they display the latest Scene pose again. The example updates physics before
creating the render view and resets elapsed time while its window is minimized.
`SceneBinding` publishes simulated poses and samples both hammer parts' target poses.

Collider dimensions are explicit and use meters. They do not come from mesh scale.
The hammer parts and spheres keep root transforms with identity scale. The decorative
ground mesh is scaled independently; the plane collider has no render dependency.
Gravity uses meters per second squared and initial velocities use meters per second.
The directional shadow uses the default 2 cm receiver normal offset. On the dense
sphere pool this removes visible self-shadow bands while retaining contact shadows
on the ground.
The example's `Stopwatch` feeds real elapsed seconds to a fixed 1/60-second
accumulator with a five-step per-frame work limit. If the application falls behind,
the helper retains the backlog. At 1000 FPS, most render frames show the latest
physics pose again; the sample does not interpolate poses.

Requires a display, Vulkan 1.3 and the Khronos validation layer. CUDA is not needed.

Windows (MSVC):

```powershell
cmake --preset msvc-development
cmake --build --preset msvc-development --target physics_demo --parallel
./build-msvc-development/examples/physics/physics_demo.exe
```

Linux (GCC):

```sh
cmake --preset gcc-development
cmake --build --preset gcc-development --target physics_demo --parallel
./build-gcc-development-Linux/examples/physics/physics_demo
```
