# Physics: a pendulum and colored balls

`physics_demo` runs a kinematic pendulum through six dynamic spheres on a flat
track. The beam moves at a fixed four-second period; the spheres return to their
starting row at the end of each cycle so contact remains visible. The camera
looks down across the track at an oblique angle, with one directional light.

The example is a CPU physics prototype. `PhysicsWorld` owns one kinematic box,
one static plane and six dynamic sphere colliders. Each bound object is a
unit-scale Scene root, with collider dimensions supplied explicitly. The frame
loop passes elapsed time to `PhysicsWorld::update` as a chrono duration. Its callback reads the
world's fixed interval to advance the pendulum and reset the balls each cycle, then calls
`SceneBinding::step` to sample the target and publish poses. The beam's
per-step travel stays small relative to the spheres, so the demo does not need
continuous collision detection. When the window is minimized or rendering is
suspended, the clock restarts on resume instead of simulating the suspended interval.

## Build and run

From the repository root:

Windows:

```powershell
cmake --preset msvc-development
cmake --build --preset msvc-development --target physics_demo --parallel
.\build-msvc-development\examples\physics\physics_demo.exe
```

Linux:

```sh
cmake --preset gcc-development
cmake --build --preset gcc-development --target physics_demo --parallel
./build-gcc-development-Linux/examples/physics/physics_demo
```

Close the window to exit. See [step a physics world](../../docs/use-cases/step-physics-world.md)
for the fixed-step and Scene-binding contracts.
