# Soul code style and best practices

This guide covers the engine, RenderLab, samples, and tests. The build and formatter
settings below come from the repository. The other conventions are defaults for new code.
When a module differs, follow its surrounding API and leave unrelated code alone.

## File layout and formatting

- [CMake](CMakeLists.txt) requires C++23 with compiler extensions off. The MSVC build disables
  exceptions and RTTI by default. Keep engine code usable with both disabled.
- Pair `snake_case.h` with `snake_case.cpp`. Use `#pragma once` in C++ headers. Keep template
  definitions in the header. When a source file has a matching header, include it first.
- Use quoted paths such as `"core/vector.h"` for engine headers. Group standard, third-party,
  and project includes in separate blocks. Preserve the local block order.
- Use the module namespace, such as `soul::gpu` or `soul::memory`. Put file-local helpers in an
  unnamed namespace. Use `impl` for header helpers that need a name across translation units.
- [clang-format](.clang-format) uses two spaces, a 100-column limit, and indented namespaces.
  Brace single-statement branches and loops. Put opening braces on their own line.
  Attach `*` and `&` to the type. Let the formatter align assignments and wrap parameters.
- [cmake-format](cmake-format.yaml) also uses two spaces and a 100-column limit.

## Names and declarations

| Kind | Convention | Examples |
| --- | --- | --- |
| Classes, structs, enums, and domain aliases | PascalCase | `LinearAllocator`, `BufferDesc`, `TextureID` |
| Functions, methods, parameters, and locals | snake_case | `get_marker`, `submit_pass`, `shader_source` |
| Private data members | Trailing underscore | `allocator_`, `program_id_` |
| Public aggregate fields | No suffix | `usage_flags`, `entry_points` |
| Named factories in core types | PascalCase | `String::From`, `Vector<T>::WithCapacity`, `ResultT::Ok` |
| Constants and enum values | UPPER_SNAKE_CASE | `INLINE_ELEMENT_COUNT`, `BufferUsage::TRANSFER_DST` |
| Container aliases | snake_case | `value_type`, `const_iterator` |
| Core type concepts and boolean traits | Often `ts_` and `_v`, respectively | `ts_copy`, `can_clone_v` |
| Engine macros | `SOUL_` prefix | `SOUL_ASSERT`, `SOUL_LOG_ERROR` |

Use trailing return types for functions that return a value. Mark read-only member functions
`const`. Use `[[nodiscard]]` for queries and factories where discarding the result is a mistake.
Both `void f()` and `auto f() -> void` occur in the engine. Match neighboring declarations.

Strive for **Almost Always const**. Declare locals and read-only references `const` by
default. Leave a value mutable when you change it, pass it as an output, or move from it.
Use `constexpr` for compile-time constants.

Prefer `auto` when it improves readability. For example, `const auto size = scene.get_viewport();`
keeps the focus on the query, and `auto vertices = Vector<Vertex>::WithSize(count);` avoids
repeating the type. Keep the type explicit when it conveys a unit, precision, or conversion.
Use `const auto&` to borrow a read-only object without copying it.

In [string_util.cpp](soul/src/misc/string_util.cpp), `find_char` returns the first match.
The caller can distinguish a match at index zero from `nilopt`.

```cpp
auto find_char(StringView str_view, char c, usize offset) -> Option<usize>
{
  for (usize char_i = offset; char_i < str_view.size(); char_i++)
  {
    if (str_view[char_i] == c)
    {
      return char_i;
    }
  }
  return nilopt;
}
```

Use Soul's scalar aliases in engine interfaces, such as `b8`, `i32`, `u32`, and `f32`.
Use [`usize`](soul/src/core/integer.h) for container sizes and indices. Soul defines it as `u64`.
Keep narrower counts explicit when an API requires them.

Constrain templates with the concept that matches the operation. For example,
[`Vector::FillN`](soul/src/core/vector.h) requires `ts_copy<T>`, while `GenerateN` takes a
generator that produces a fresh `T` for each element.

For descriptors, give fields sensible defaults and use designated initializers in declaration
order. If a descriptor is a cache key, keep `operator==` and `soul_op_hash_combine` consistent.
See `Rect2D` in [GPU types](soul/src/gpu/type.h).

For [`FlagSet<E>`](soul/src/core/flag_set.h), start the scoped enum at zero, use consecutive
values, and put `COUNT` last. The values are bit indices. For example, `BufferUsage::INDEX`
selects bit zero.

## Data structures

Use [Soul core](soul/src/core) data structures. Do not use STL data structures in project code.
Standard algorithms and utilities such as `std::ranges::find` and `std::move` work with Soul types.

| Need | Soul type |
| --- | --- |
| Fixed-size array | [`Array<T, N>`](soul/src/core/array.h) |
| Growable sequence | [`Vector<T>`](soul/src/core/vector.h) or [`SBOVector<T>`](soul/src/core/sbo_vector.h) for inline storage |
| Keyed lookup | [`HashMap<K, V>`](soul/src/core/hash_map.h) or [`BTreeMap<K, V>`](soul/src/core/btree_map.h) for ordered keys |
| Text | [`String`](soul/src/core/string.h) or [`StringView`](soul/src/core/string_view.h) for borrowed text |
| Optional value or alternatives | [`Option<T>`](soul/src/core/option.h) or [`Variant<Ts...>`](soul/src/core/variant.h) |

## Ownership and lifetimes

Choose a signature that tells the caller what happens to the argument.

| Intent | Soul idiom |
| --- | --- |
| Read an existing object | `const T&` |
| Require a non-null pointer, often an output or service | [`NotNull<T*>`](soul/src/core/not_null.h) |
| Allow a missing pointer | `MaybeNull<T*>`, an alias for `Option<NotNull<T*>>` |
| Borrow a sequence | [`Span<const T*>`](soul/src/core/span.h) for reads or `Span<T*>` for writes |
| Borrow text | [`StringView`](soul/src/core/string_view.h), an alias for `Span<const char*>` |
| Supply a compile-time name | [`CompStr`](soul/src/core/comp_str.h), as in `"Tone Map Pass"_str` |
| Consume a generic container element | [`OwnRef<T>`](soul/src/core/own_ref.h), as in `Vector<T>::push_back` |

Soul's `Span` takes a pointer type as its first argument. Its second argument specifies the
count type. Use `items.cspan<u32>()` for a parameter of type `Span<const T*, u32>` when the
count fits in `u32`.

Views borrow their storage. Reacquire them after a reallocation. A `StringView` can end in
the middle of a string. For an API that needs a null terminator, keep a [`String`](soul/src/core/string.h)
alive and pass its `c_str()`.

### Moves, copies, and allocation

- **Do not expose custom copy constructors or copy assignment operators.** If copying
  requires custom logic, provide `clone()` and `clone_from()` instead. As in
  [`Vector<T>`](soul/src/core/vector.h), use `auto copy = source.clone();` to create an
  independent copy or `dest.clone_from(source);` to replace an existing value. These
  calls make potentially expensive copies explicit.
- Move a named owner with `std::move` when giving it up. In generic code,
  [`duplicate`](soul/src/core/objops.h) calls `clone()` for
  [`ts_clone`](soul/src/core/type_traits.h) types and copies otherwise.
- `OwnRef<T>` holds a reference. Consume it during the call. It accepts a const reference for
  trivially copyable types and an rvalue for other types.
- Pass the caller's allocator to owned containers. Declare the allocator before its containers
  so it outlives them. Use [`runtime::ScopeAllocator`](soul/src/runtime/scope_allocator.h)
  for temporary data, as in [RenderCompiler](soul/src/gpu/impl/vulkan/render_compiler.cpp).
- Keep temporary allocations within the scope. Move construction and plain `clone()` both
  reuse the source vector's allocator. To retain the contents of a scratch `Vector<u32>`,
  use `scratch.clone(destination_allocator)` with a longer-lived allocator.

### Choosing a vector operation

| Intent | [`Vector`](soul/src/core/vector.h) operation |
| --- | --- |
| Start with `n` elements | `WithSize(n)` value-initializes the elements. |
| Reserve space for appends | `WithCapacity(n)` starts empty. |
| Delete when order does not matter | `remove(i)` fills the gap with the last element. |

## Absence, errors, and assertions

Use [`Option<T>`](soul/src/core/option.h) and `nilopt` for an expected absence, such as a
failed search. Use [`Result<T, E>`](soul/src/core/result.h) when the caller needs the reason
for failure. Construct the two outcomes with `Ok` and `Err`.

Check `is_some()`, `is_ok()`, or `is_err()` before accessing an uncertain outcome. Borrow the
value with `some_ref()`, `ok_ref()`, or `err_ref()`. To take a nontrivial success value after
the check, use `std::move(result).unwrap()`.

**Keep required work outside assertions.** When `SOUL_ASSERT_ENABLE` is undefined,
[`SOUL_ASSERT` and `SOUL_PANIC`](soul/src/core/panic.h) expand to no-ops. Validate external
input in ordinary control flow. On failure, return or propagate the error even if you also
emit a diagnostic.

## Render passes and deferred work

[`RenderGraph::add_pass`](soul/src/gpu/render_graph.h) calls setup immediately and stores
the execution callback in the pass node. The [tone mapping pass](renderlab/render_nodes/tone_map/tone_map_node.cpp)
shows how to pass resources between those phases.

1. In setup, declare reads and writes through the builder. Store the returned node IDs in the
   pass parameter struct. For example, `builder.add_uav(output_texture)` returns the written
   version of the texture. Pass that version to downstream consumers.
2. In execution, resolve descriptors and pipeline state through the registry. Push commands
   to the command list. Capture local values such as the viewport by value. A reference or
   captured `this` must remain valid until execution finishes.
3. Keep push constants and workgroup dimensions in a [shared header](renderlab/render_nodes/tone_map/tone_map.shared.hlsl)
   that both C++ and [Slang](renderlab/render_nodes/tone_map/tone_map_main.hlsl) include.
   Check that the registered entry point matches the shader, such as `cs_main`.

The same lifetime rule applies to runtime tasks. [CommandList](soul/src/gpu/command_list.h)
waits for the task before reading its output or leaving the scope of captured locals.

## Tests and local checks

Follow [test_vector.cpp](test/test_vector.cpp) for container tests. Exercise empty and
nonempty inputs, trivial elements, and objects with nontrivial lifetimes. Use
[`TestAllocator` and `TestObject`](test/util.h) to check allocation and lifetime behavior.
For result types, cover both outcomes as in [test_result.cpp](test/test_result.cpp).

Register a new test executable and its CTest name in [test/CMakeLists.txt](test/CMakeLists.txt).
For example, the build target `test_vector` runs as `gtest_vector` under CTest.
After configuring the [MSVC debug preset](CMakePresets.json), run the vector test from
the repository root.

## System architecture

**Encapsulate state where you can enforce its invariants.** Prefer a plain `struct` for
related data. Use a `class` when its public API can prevent invalid state changes, not
just because the data represents a real-world object.

[`Vector<T>`](soul/src/core/vector.h) is a `class` because it can enforce
`size() <= capacity()` on its own. Callers cannot change the size or capacity directly.
When the vector is full, `push_back()` grows the storage before adding the new element.

When an invariant spans multiple records, enforce it in the system that owns them.
Treat the collection of records as the system’s database. Put operations that must keep
those records consistent on the system rather than giving each record references to the
others.

For example, [`gpu::System`](soul/src/gpu/system.h) returns a `TextureID` or `BufferID`
when it creates a resource. Callers pass the ID back to the system to destroy the resource.
Neither resource needs a `Texture` or `Buffer` wrapper that points back to the system.

Thinking in terms of systems and databases makes **data-oriented design** easier.
Instead of following pointers through a web of individually allocated objects scattered
across the heap, the system can scan related records in contiguous memory.

Choose the data layout based on which fields frequent operations access together. For
example, if the system scans resource lifetimes every frame, it can store lifetime data
in a compact array apart from rarely used debug names. The scan then reads less data,
and callers still use the same IDs.