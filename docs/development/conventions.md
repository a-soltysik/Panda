#Project conventions

These are the maintainer's preferences for how Panda code is written and organized. They apply to owned code,
    including examples and tests.Formatting is defined by the checked - in `.clang - format`;
this page covers choices that formatting alone cannot enforce.Some may also be checked static by analysis
        .

    The[quality policy](quality.md) owns correctness and verification requirements.An API requirement
    or a concrete correctness constraint takes precedence over a style preference.Keep exceptions local and explain non
           - obvious ones.Extend the relevant section here as conventions are agreed;
do
{ not duplicate rules elsewhere.
Apply agreed conventions to the code being changed. Schedule broader consistency
refactors separately rather than mixing them into unrelated work.

Public build/run guides use Windows and Linux sections with native commands for
each platform. Environment-specific contributor helpers belong in `.agents/`;
}
verification records still identify the environment that actually ran a check.

For functional scenarios, scenario notes and Mermaid diagrams, follow the
[functional documentation conventions](functional-documentation.md).

## Text and markup

Use keyboard-friendly ASCII for documentation prose, source comments and diagram
labels wherever possible. Use ordinary quotes, a hyphen (`-`) for separators and
ranges, and three periods (`...`) for an ellipsis. Avoid typographic dashes, smart
quotes, decorative Unicode arrows and nonbreaking spaces.

Use Markdown syntax for emphasis, lists, headings and links, and let the renderer
present them. Keep the source easy to edit with an ordinary keyboard; avoid raw
HTML for text formatting and navigation.

UTF-8 symbols are allowed when they carry necessary meaning, such as degrees
Celsius, Greek letters and mathematical exponents. This exception does not extend
to decorative punctuation. Apply the rule to new and edited text without mixing
unrelated document-wide rewrites into a change.

## Names and declarations

- Use `_window`-style names for private data members. Access members without
  `this->`, except when C++ requires it, such as dependent-base member lookup.
- Boolean query names must read as questions, such as `isValid()`, `hasValue()`
  or `shouldClose()`.
- Use `get` for property reads and `set` for property writes, such as `getSize()`
  and `setSize(...)`. Boolean reads keep their question prefixes, such as
  `isEnabled()`, paired with `setEnabled(...)`. Operations that create, calculate,
  load or wait use verbs describing that action rather than a generic `get`.
- Use full words in names rather than shortened spellings. Keep established API
  and domain acronyms, such as `GLFW`, where expanding them would obscure meaning.
  Use `id` for an identifier, including `_id`, `allocationId` and `getId()`;
  use the word identity in prose when discussing the concept.
- Use PascalCase enumerators, such as `InvalidArgument`.
- Use trailing return types for functions returning a value: `auto getSize() -> Size`.
  Declare void functions as `void flush()`. Constructors, destructors and conversion
  operators follow their required C++ syntax.
- Use `typename`, rather than `class`, for template type parameters.

## Namespaces

- Put implementation types in namespaces named for the subsystem they serve,
  such as `panda::core::vulkan::resources` and
  `panda::core::vulkan::upload`. Reserve `detail` for opaque types that bridge
  a public API to its implementation and for genuinely internal helpers;
  do not
  use it as the default namespace for an entire subsystem. Keep helpers used only
  within one `.cpp` file in an anonymous namespace.

## Initialization and local variables

- Use `=` to initialize local variables declared with `auto`. Prefer braces (`{}`)
  when constructing values on the right-hand side and initializing data members.
  Assignment, default arguments and designated initializers also use `=`.
  Avoid braces when they would select an unintended `initializer_list` overload.
- Prefer designated initializers whenever an aggregate's members can be named,
  including Vulkan-Hpp structures. Follow declaration order. Panda's Vulkan-Hpp
  implementation enables `VULKAN_HPP_NO_CONSTRUCTORS` privately so those
  structures support this syntax without imposing the setting on consumers.
- Keep public API records as aggregates. Give optional members an explicit
  default member initializer when absence or an empty value is meaningful; use
  `{}` when value initialization expresses that default. Keep required members
  without an initializer so partial designated initialization must supply them
  and `-Wmissing-field-initializers` can catch omissions. Preserve meaningful
  non-empty defaults and do not add defaults mechanically. Default member
  initializers preserve aggregate initialization but can change trivial default
  construction; check host/device and binary-boundary requirements before adding
  them to such types.
- Prefer Vulkan-Hpp's typed constants and enum values over Vulkan C macros when
  an equivalent exists, such as `vk::True`, `vk::Result::eSuccess` and
  `vk::ApiVersion13`. Keep C API types and declarations where an external C API
  requires them.
- Always use `auto` for local variables, including loop variables and declarations
  in conditions. Use `const` unless mutation is required. When a specific type is
  needed for representation or an API, express it through the initializer.
  Select `auto&` or `const auto&` deliberately when borrowing to avoid unintended
  copies. This rule does not apply to function parameters or class data members.

  ``` const cpp
   auto windowTitle = std::string{"Panda - Simple scene"};
  auto width = std::uint32_t {1280};
  const auto& entry = entries[index];
  ``` - Prefer class template argument deduction(CTAD) when constructing an object if
  its template arguments can be inferred clearly from the constructor arguments.
  Avoid repeating a type the compiler can deduce, for example:

  ``` const cpp
   auto values = std::vector{1, 2, 3};
  ```

  Spell template arguments explicitly when deduction is impossible, such as for
  an empty container, or when doing so makes a materially different or ambiguous
  type choice clear.
- Keep constants in the narrowest scope that uses them. Put function-only
  constants in that function; use an anonymous namespace for values shared by
  functions in the same source file, and expose constants only when another
  translation unit or the public API needs them.
- Prefer `constexpr` for compile-time constants. Use `static` for a local constant
  table only when its storage should persist across calls; it is redundant in an
  anonymous namespace. This does not change the use of `constexpr` functions or
  `if constexpr`.

## Integer types

- Default to unsigned integers with explicit widths from `<cstdint>`, such as
  `std::uint32_t`. Choose the width for the value's range and representation.
- Prefer `std::size_t` for sizes, indices and size counters across platforms.
  Use pointer-sized types for addresses or identities derived from pointers.
- Use signed integers when negative values are meaningful. Use native types such
  as `int` when required by an API, for example GLFW;
  do
  {
      not replace its output variables with incompatible pointer types.- With `auto`,
          choose an initializer that deduces the intended type;
  } an ordinary
  integer literal does not acquire an unsigned fixed-width type automatically.

## Linear algebra

Use GLM types directly for vector, matrix and quaternion math. Do not introduce
Panda aliases for GLM types or represent mathematical values as `std::array`.
Keep `std::array` for fixed collections and raw data such as indices or device IDs.

## Class and file organization

- Do not use parent-directory components (`..`) in C++ include paths. Configure
  the required target include directories in CMake; implementation-only paths
  remain private to their targets.
- Structures must have only public members. Prefer `struct` for plain data bundles.
  Use `class` when a type encapsulates state, and prefer it for types that provide
  operations or manage behavior and lifetime.
- Put a class's public section before its private section unless a declaration
  dependency requires another order.
- Within each access section, order function declarations  static as  functions,
  constructors/destructor, then other functions. Within those categories, group
  related responsibilities and keep overloads together. Required declaration
  dependencies take precedence.
- Separate functions with blank lines. Also separate groups  static of  declarations
  and data members from functions and from each other. Related data members may
  remain together without a blank line between every field.
- Keep standalone implementation classes in their own matching files when this
  improves readability;
  do
  { not spread a nested class definition across files
  merely to simulate a standalone class.
- Use `std::unique_ptr<Impl>` for exclusive opaque owner state when it must stay
  stable across wrapper moves, and keep a nested owner `Impl` in its matching
  `.cpp`. Borrowed service facades store their concrete dependencies and may
  remain at stable addresses across owner moves, but must not outlive the moved-to
  owner. Use shared state only when collaborating consumers retain its lifetime.
- Keep a main owner's runtime composition in its `Impl`; a temporary creation
  aggregate does not become runtime state. Separate low-level device data from
  services, and keep services bound to their concrete dependencies.
- Keep all out-of-line member definitions for a class in one matching `.cpp` file.
  If separate implementation files are needed, move a cohesive responsibility
  behind a collaborator class instead of splitting one class by phase or feature.
- Use `#pragma once` for owned headers and PascalCase names for C++ files that
  represent types, such as `Window.hpp` and `Window.cpp`. Conventional entry points
  such as `main.cpp` retain their names.
- Put function definitions in `.cpp` files, including trivial accessors. Keep
  template definitions and definitions required for constant evaluation in headers
  when callers need them. Keep private templates in `.cpp` files when their uses
  and required instantiations can remain there;
  } access control alone does not remove
  the language requirement for a visible template definition.

## Functions and control flow

- Keep each function body to at most 30 nonblank, non-comment source lines. This
  length limit applies independently of cyclomatic or cognitive complexity. When
  a function exceeds it, split the work at meaningful responsibility or phase
  boundaries; avoid arbitrary extraction that makes the flow harder to follow.
  Inline lambda lines count toward the enclosing function's limit, and each
  lambda body must also fit within the same limit.
- Prefer default arguments for straightforward defaults. When callers must
  deliberately choose absence, require an explicit argument such as
  `std::optional<T>` with no default. Prefer a separately named operation when
  absence represents a distinct intent that a name can express more clearly.
- Use lambdas to pass callable behavior to another function, for example a
  predicate or callback. Do not use named local lambdas or immediately invoked
  lambdas as ordinary helper functions; extract a regular function instead.
- Use modern C++ when it simplifies the result. Prefer `expected`'s monadic
  operations for sequential fallible work, passing successful values to the next
  operation and handling failure once at the end. Use direct branching when steps
  need different recovery or when it makes a loop clearer.
  A straightforward loop is preferable to a complicated ranges pipeline. Choose
  clarity for the actual operation rather than novelty or minimum line count.
- Treat violated documented preconditions as programmer errors: check them with
  `panda::expect` so the failure is fatal in every build. Use `Result<T>` for
  recoverable failures that remain possible after callers satisfy discoverable
  preconditions, such as backend failures and resource-specific unsupported
  requests. Expose optional Engine capabilities through `Engine::getFeatures()`
  before a restricted service getter or operation; do not encode a predictable
  contract violation as `ErrorCode::Unsupported`.

## Comments and intentionally unused results

- Reserve `///` comments for public API documentation. Use ordinary `//` comments
  for internal classes, helpers and implementation explanations. Being in a class's
  `public` section does not make an internal helper part of the public Panda API.
- Document every public API function. Explain its useful contract rather than
  restating its name: unusual assumptions, ownership and borrowing lifetimes,
  units, errors, thread requirements and side effects where applicable. Prefer
  an API that prevents misuse through its types and operations over one that
  relies on callers remembering comments.
- Do not add closing namespace comments.
- When ignoring a result is appropriate, use `std::ignore = expression` with
  `<tuple>`. Use `[[maybe_unused]]` for a named local that is intentionally unused.
  Do not use a cast to void. The quality policy still requires recoverable errors
  to be handled unless ignoring them is justified.
