# Panda documentation

Use this index to find product capabilities, application flows, design contracts
and contributor guidance. Contracts describe current behavior and constraints;
the workflow and quality policy explain how to make and verify changes.

| Question                                              | Read                                                                                                                                                                                                                              |
|-------------------------------------------------------|-----------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------|
| What can Panda do, and which module do I need?        | [Capability catalog](features.md), [examples](../examples/README.md)                                                                                                                                                              |
| How do I get started with a runnable program?         | [Quick start](../README.md#quick-start), [simple scene](../examples/simple_scene/README.md)                                                                                                                                       |
| How does an application use Panda?                    | [Use cases and implementation flows](use-cases/README.md)                                                                                                                                                                         |
| What behavior and limits does the API guarantee?      | [Resources and frames](design/contracts/resources.md), [rendering](design/contracts/rendering.md), [scenes and import](design/contracts/scene.md), [compute](design/contracts/compute.md), [physics](design/contracts/physics.md) |
| How is Panda consumed and configured?                 | [Package and toolchain](design/package-and-toolchain.md)                                                                                                                                                                          |
| How do I develop and verify a change?                 | [Workflow](development/workflow.md), [quality policy](development/quality.md), [conventions](development/conventions.md), [test organization](development/testing.md)                                                          |
| How are functional scenarios documented?              | [Functional documentation conventions](development/functional-documentation.md), [scenario template](use-cases/template.md)                                                                                                       |
| How do I measure performance?                         | [Benchmarking](development/benchmarking.md), [benchmark README](../benchmarks/README.md)                                                                                                                                       |

Specifications own intended behavior and invariants; use cases connect that
behavior to code. The workflow and quality policy describe implementation,
verification and review. Generated API documentation belongs in the build output,
not this source tree.
