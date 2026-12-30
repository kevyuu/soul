# Soul

A **Vulkan 1.3 rendering engine** and **C++23 systems foundation** built from scratch—combining a declarative RenderGraph, full bindless GPU execution, hardware ray tracing, a lock-free work-stealing job system, composable memory allocators, and a Rust-inspired core library without C++ exceptions or RTTI.

![Soul RenderLab Hybrid Ray-Tracing Showcase](teaser_images/teaser.png)

> **Video Demo:** [Watch on YouTube](https://www.youtube.com/watch?v=qsXRj9AflO4)  
> **Engineering Standards:** [Code Style & Best Practices](CODE_STYLE.md)

---

## Highlights at a Glance

- **Declarative Vulkan 1.3 RenderGraph** with automatic dependency resolution, dead-pass culling, transient resource management, subresource barriers, intra-queue `VkEvent`s, and cross-queue timeline semaphores.
- **Bindless GPU Architecture** powered by `VK_EXT_descriptor_indexing`, runtime Slang-to-SPIR-V compilation, shared C++/Slang headers, and automatic multi-threaded secondary command buffer recording.
- **Real-Time Hybrid Ray-Tracing Renderer (`RenderLab`)** featuring ray-traced shadows, RTAO, ray-traced reflections, SVGF-style spatio-temporal denoising, DDGI probe-based global illumination, TAA, and ACES tone mapping.
- **Lock-Free Work-Stealing Job System** built around a Chase-Lev deque, cache-line-sized tasks, divide-and-conquer `parallel_for`, and per-thread scratch allocators.
- **Rust-Inspired C++23 Core & Allocator Stack** compiled with exceptions and RTTI disabled (`/EHs-c- /GR-`), featuring `Option<T>`, `Result<T, E>`, `SoaVector`, `RobinTable`, `ChunkedSparsePool`, and composable debug/profiling allocator proxies.
- **Tested & Instrumented** with GoogleTest suites, headless GUI checks, standalone Vulkan samples, AddressSanitizer presets, and Tracy/NVTX profiling integration.

---

## Architecture & Systems

### 1. Declarative RenderGraph & Bindless Vulkan Backend ([`soul/src/gpu`](soul/src/gpu))

Soul abstracts Vulkan 1.3 behind a compile-and-execute frame graph so render passes declare *what* resources they read and write while the backend manages scheduling, lifetimes, and synchronization.

- **DAG Compilation & Hazard Tracking** ([`render_graph.h`](soul/src/gpu/render_graph.h), [`render_graph_execution.cpp`](soul/src/gpu/impl/vulkan/render_graph_execution.cpp)):
  - Models versioned resource handles (`BufferNodeID`, `TextureNodeID`, `TlasNodeID`, `BlasGroupNodeID`) and builds a `PassDependencyGraph` tracking RAW, WAW, and WAR dependencies.
  - Performs backwards reachability analysis from external outputs to cull unused passes (`compute_active_passes`), then schedules active passes by dependency level (`compute_pass_order`).
  - Automatically derives resource usage flags, manages transient internal buffers/textures, transitions image layouts per subresource, and emits minimal pipeline barriers, intra-queue `VkEvent` waits/signals, and cross-queue timeline semaphores across graphics, compute, and transfer queues.
- **Global Bindless Descriptor Tables** ([`bindless_descriptor_allocator.h`](soul/src/gpu/impl/vulkan/bindless_descriptor_allocator.h)):
  - Uses `VK_EXT_descriptor_indexing` with global arrays (512K storage buffers, 512K sampled images, 512K storage images, 4K samplers, and 512 acceleration structures) indexed by typed `DescriptorID` handles passed via push constants.
- **Runtime Slang Compilation & Shared Host/Device Types** ([`shader_compiler.cpp`](soul/src/gpu/impl/vulkan/shader_compiler.cpp), [`sl_type.h`](soul/src/gpu/sl_type.h)):
  - Compiles each program with the Slang API and emits SPIR-V 1.6 directly for Vulkan 1.3. Shaders include [`soul.slangh`](soul/shaders/soul.slangh) for Soul types and bindless resource helpers. Existing `.hlsl` files are included as Slang source to preserve asset paths.
  - Push constants, workgroup dimensions, and GPU structs live in `*.shared.hlsl` headers included by both C++ and Slang. Raw buffer matrices use row-major storage. Use `SOULSL_COLUMN_MAJOR` on push constant matrices to preserve the existing layout.
- **Automatic Multi-Threaded Command Recording** ([`command_list.h`](soul/src/gpu/command_list.h)):
  - When a raster pass exceeds `SECONDARY_COMMAND_BUFFER_THRESHOLD` (128 draw commands), `CommandList::push` transparently distributes command recording across worker threads via `parallel_for` into per-thread secondary `VkCommandBuffer`s and executes them with `vkCmdExecuteCommands`.
- **Hardware Ray Tracing & GPU Memory**:
  - Integrates both `VK_KHR_ray_tracing_pipeline` (shader binding tables for raygen/miss/hit groups) and inline `VK_KHR_ray_query`, with BLAS groups and TLAS builds tracked as first-class RenderGraph resources.
  - Uses `volk` for dynamic Vulkan dispatch, `VulkanMemoryAllocator` (VMA) for GPU allocations, and cached `VkRenderPass`/pipeline state objects ([`object_cache.h`](soul/src/gpu/object_cache.h)).

```cpp
// Example: declarative pass setup + deferred bindless execution
const auto& pass = render_graph->add_compute_pass<ToneMapParameter>(
  "Tone Map Pass"_str,
  [&](auto& param, auto& builder)
  {
    param.input_texture  = builder.add_srv(input_node);
    param.output_texture = builder.add_uav(output_node);
  },
  [this, viewport](const auto& param, auto& registry, auto& command_list)
  {
    ToneMapPC pc = {
      .input_texture  = registry.get_srv_descriptor_id(param.input_texture),
      .output_texture = registry.get_uav_descriptor_id(param.output_texture),
    };
    command_list.template push<gpu::RenderCommandDispatch>({
      .pipeline_state_id  = registry.get_pipeline_state({.program_id = program_id_}),
      .push_constant_data = &pc,
      .push_constant_size = sizeof(ToneMapPC),
      .group_count        = {viewport.x / WORK_GROUP_SIZE_X, viewport.y / WORK_GROUP_SIZE_Y, 1},
    });
  });
```

---

### 2. Hybrid Ray-Tracing Pipeline & Editor ([`renderlab`](renderlab))

**RenderLab** is a real-time interactive renderer and scene editor built on top of Soul. Its modular `RenderPipeline` ([`hybrid_render_pipeline.h`](renderlab/hybrid_render_pipeline.h)) connects composable `RenderNode`s with live output and per-channel inspection in the UI.

```mermaid
flowchart LR
  GBuf["G-Buffer\n(Current + Prev Frame)"]
  Shadow["RT Shadows\n(Ray Query + SVGF)"]
  RTAO["RTAO\n(Ray Query + Bilateral)"]
  DDGI["DDGI\n(RT Pipeline + Probes)"]
  RTRefl["RT Reflections\n(RT Pipeline + SVGF)"]
  Deferred["Deferred PBR\nShading"]
  AA["TAA, DLAA or DLSS"]
  ToneMap["ACES Tone Map"]

  GBuf --> Shadow --> Deferred
  GBuf --> RTAO --> Deferred
  GBuf --> DDGI --> Deferred
  GBuf --> RTRefl --> Deferred
  GBuf --> Deferred --> AA --> ToneMap
```

- **G-Buffer Pass** ([`gbuffer_generate_node.cpp`](renderlab/render_nodes/gbuffer_generate/gbuffer_generate_node.cpp)): Outputs albedo/metallic, normal/roughness, emissive, motion vectors/curvature, mesh IDs, and depth while retaining previous-frame buffers for temporal reprojection.
- **Ray-Traced Shadows & RTAO** ([`shadow_node.cpp`](renderlab/render_nodes/shadow/shadow_node.cpp), [`rtao_node.cpp`](renderlab/render_nodes/rtao/rtao_node.cpp)):
  - Traces inline `RayQuery` rays with Sobol + scrambling-ranking blue-noise sampling and packs 1-bit per-pixel results across 8×4 workgroups into `R32UI` bitmasks using `groupshared` `InterlockedOr` to cut memory bandwidth.
  - Denoises via temporal reprojection, tile classification with indirect compute dispatches, and SVGF-style variance-guided edge-stopping À-Trous / bilateral spatial filters.
- **Ray-Traced Reflections** ([`rt_reflection_node.cpp`](renderlab/render_nodes/rt_reflection/rt_reflection_node.cpp)): Uses a hardware ray-tracing pipeline (`rgen`/`rmiss`/`rchit` SBT) with blue-noise sampling, temporal accumulation, tile classification, and variance-guided spatial filtering.
- **Dynamic Diffuse Global Illumination (DDGI)** ([`ddgi_node.cpp`](renderlab/render_nodes/ddgi/ddgi_node.cpp)): Hardware ray-traced probe grid using octahedral irradiance and Chebyshev depth-moment encoding, `groupshared` ray-gather updates, probe border stitching, hysteresis blending, and live 3D probe/ray visualization overlays.
- **Deferred PBR, Anti-aliasing & Tone Mapping** — [Deferred shading](renderlab/render_nodes/deferred_shading/deferred_shading_main.hlsl) combines direct lighting, split-sum BRDF LUT, shadows, RTAO, DDGI irradiance, and specular reflections. The hybrid pipeline runs [TAA](renderlab/render_nodes/taa/taa_main.hlsl) or [DLAA/DLSS](renderlab/render_nodes/dlss/dlss_node.cpp) before [ACES filmic tone mapping](renderlab/render_nodes/tone_map/tone_map_main.hlsl).
- **Interactive Editor & Async Scene Streaming** ([`editor/view.cpp`](renderlab/editor/view.cpp), [`asset/load_batch.h`](renderlab/asset/load_batch.h)):
  - Docking ImGui/ImGuizmo workspace with viewport, scene hierarchy, entity inspector, render pipeline/channel inspector, scene settings, and an `imnodes` graph panel.
  - Asynchronous glTF importer (`cgltf` + `mikktspace`) backed by `LoadBatch`, offloading CPU-side mesh/texture preparation onto Soul background workers with bounded memory budgets, progress UI, and cancellation.

---

### 3. Rust-Inspired C++23 Core Library ([`soul/src/core`](soul/src/core))

Soul replaces much of the C++ STL with an explicit, predictable foundation compiled with **C++23, exceptions off, and RTTI off** by default:

- **Explicit Ownership & Safety Types**: `Option<T>` ([`option.h`](soul/src/core/option.h)), `Result<T, E>` ([`result.h`](soul/src/core/result.h)), `Variant<Ts...>` ([`variant.h`](soul/src/core/variant.h)), `NotNull<T*>` ([`not_null.h`](soul/src/core/not_null.h)), `MaybeNull<T*>`, `OwnRef<T>` (enforces move semantics for nontrivial types while allowing value borrows for trivial ones), `CompStr`, and `FlagSet<E>` / `FlagMap<E, T>`.
- **No Hidden Deep Copies**: Owning containers disable copy construction/assignment in favor of explicit `clone()` / `duplicate()` calls and explicit allocator propagation.
- **Cache-Conscious Data Structures**:
  - [`SoaVector`](soul/src/core/soa_vector.h) — compile-time Structure-of-Arrays container over `Tuple<Ts...>` for contiguous per-field iteration.
  - [`RobinTable`](soul/src/core/robin_table.h) — Robin Hood open-addressing hash table packing 5-bit probe sequence length (PSL) and 3-bit hoisted hash fingerprints into 1-byte metadata entries.
  - [`ChunkedSparsePool`](soul/src/core/chunked_sparse_pool.h) — page-chunked handle pool with stable IDs and pluggable synchronization.
  - [`SBOVector`](soul/src/core/sbo_vector.h), [`Vector`](soul/src/core/vector.h), [`BitVector`](soul/src/core/bit_vector.h), [`Bitset`](soul/src/core/bitset.h), [`Deque`](soul/src/core/deque.h), [`IntrusiveList`](soul/src/core/intrusive_list.h), and [`String`](soul/src/core/string.h).

---

### 4. Composable Memory Allocators ([`soul/src/memory`](soul/src/memory))

Every container and subsystem accepts an explicit [`memory::Allocator`](soul/src/memory/allocator.h) or draws from a thread-local allocator stack:

- **Backing Allocators**: [`LinearAllocator`](soul/src/memory/allocators/linear_allocator.h) (bump + marker rewind), [`MallocAllocator`](soul/src/memory/allocators/malloc_allocator.h), and OS virtual [`PageAllocator`](soul/src/memory/allocators/page_allocator.h) (Windows, Linux & macOS).
- **Scoped Scratch Memory**: [`runtime::ScopeAllocator`](soul/src/runtime/scope_allocator.h) binds a per-thread linear allocator to a lexical scope and automatically rewinds on exit.
- **Composable Proxy Decorators** ([`proxy_allocator.h`](soul/src/memory/allocators/proxy_allocator.h)): Wrap any backing allocator via `ProxyAllocator<Backing, MultiProxy<...>>` to layer behaviors without changing call sites:
  - `MutexProxy` — thread-safe locking
  - `ProfileProxy` — Tracy memory profiling hooks
  - `CounterProxy` — allocation/deallocation balance & leak assertions on cleanup
  - `ClearValuesProxy` — deterministic memory poisoning on alloc and free
  - `BoundGuardProxy` — front/back guard bytes (`0xAA`) to catch buffer overruns and underruns

---

### 5. Lock-Free Work-Stealing Job System ([`soul/src/runtime`](soul/src/runtime))

- **Chase-Lev Work-Stealing Deque** ([`task_deque.cpp`](soul/src/runtime/impl/task_deque.cpp)): Lock-free owner `push`/`pop` and thief `steal` with explicit C++ atomic memory orderings (`relaxed`, `acquire`, `release`, `acq_rel`).
- **Cache-Line-Aligned Tasks** ([`data.h`](soul/src/runtime/data.h), [`system.h`](soul/src/runtime/system.h)): `Task` is `static_assert`-enforced to fit in a single cache line (`SOUL_CACHELINE_SIZE`) with inline lambda storage, parent-child completion counters, and recursive divide-and-conquer `parallel_for`.
- **Per-Thread Contexts & Background Jobs**: Each worker owns a thread-local `TaskDeque`, linear `TempAllocator`, and allocator stack, plus a dedicated background job queue (`run_background`) for cross-frame work such as asynchronous scene loading.

---

## Repository Layout

| Directory | Description |
| --- | --- |
| [`soul/`](soul) | Core library (`core`, `math`, `memory`, `runtime`, `misc`), Vulkan 1.3 backend & RenderGraph (`gpu`), and windowing/ImGui layer (`app`). |
| [`renderlab/`](renderlab) | Real-time hybrid ray-tracing renderer, modular render nodes, glTF async importer, demos (Sponza, Pica Pica), and docking ImGui editor. |
| [`sample/`](sample) | Vulkan samples including [GUI Studio](sample/gui/gui_sample.cpp), a working example of the [Soul GUI API](soul/src/app/gui/README.md). |
| [`test/`](test) | [Headless GUI tests](test/test_gui.cpp) and GoogleTest suites exercising containers, algebraic types, Robin Hood hashing, sparse pools, and `LoadBatch` using custom allocation/lifetime instrumentation ([`test/util.h`](test/util.h)). |
| [`CODE_STYLE.md`](CODE_STYLE.md) | Engine conventions covering ownership, allocator discipline, RenderGraph pass design, and testing practices. |

---

## Editing shaders in Zed

Install the [Slang extension](https://zed.dev/extensions/slang) and put `slangd` on your
`PATH` using the Vulkan SDK or the Slang SDK's `bin` directory. Open the repository root
as a trusted project. [Zed's project settings](.zed/settings.json) associate `.hlsl`
and `.slangh` files with Slang and supply the shader include paths.

Include the shared header in any shader or shader string that uses Soul types or GPU helpers.
CMake copies it into each application's `shaders/` directory. When compiling directly from
the source tree, add `soul/shaders` to the shader search paths.

```hlsl
#include "soul.slangh"
```

## Building & Running

On Windows and Linux x64, CMake downloads and verifies the [Slang 2026.24.2 SDK](https://github.com/shader-slang/slang/releases/tag/v2026.24.2) on first configure.
For an offline build, extract that release and pass `-DFETCHCONTENT_SOURCE_DIR_SLANG_SDK=/absolute/path/to/slang` to CMake.
The SDK contains `cmake/slangConfig.cmake` on Windows and `lib/cmake/slang/slangConfig.cmake` on Linux. Windows builds copy the compiler and SPIR-V support DLLs beside the executables.

### Linux x64

The `linux-clang` preset uses C++23, Ninja and the `x64-linux` vcpkg triplet.
It was tested on Debian 13 with Clang 19, libstdc++ 14 and CMake 3.31.
Install the build tools and GLFW's X11 development dependencies first.

```bash
sudo apt install build-essential clang-19 cmake ninja-build git curl zip unzip pkg-config \
  libvulkan-dev libgl-dev libx11-dev libxrandr-dev libxinerama-dev libxcursor-dev libxi-dev
```

Use a full vcpkg checkout at the manifest baseline. The vcpkg submodule predates some of the
required port versions. From the Soul checkout, run

```bash
git submodule update --init
export VCPKG_ROOT="$HOME/vcpkg-soul"
git clone https://github.com/microsoft/vcpkg.git "$VCPKG_ROOT"
git -C "$VCPKG_ROOT" checkout b322364f06308bdd24823f9d8f03fe0cc86fd46f
"$VCPKG_ROOT/bootstrap-vcpkg.sh" -disableMetrics

cmake --preset linux-clang -DCMAKE_CXX_COMPILER=clang++-19
cmake --build out/build/linux-clang --parallel 4
ctest --test-dir out/build/linux-clang --output-on-failure
```

The tests can run headlessly. Running the graphical targets requires a display and a Vulkan 1.3
driver with ray tracing and ray queries. Start each program from its output directory so it
can find its shaders and assets. On Linux, RenderLab starts with the bundled Pica Pica scene
and saves data under `$XDG_DATA_HOME/Renderlab` (default `~/.local/share/Renderlab`).

```bash
(cd out/build/linux-clang/sample/triangle && ./triangle_sample)
(cd out/build/linux-clang/sample/gui && ./gui_sample)
(cd out/build/linux-clang/renderlab && ./renderlab)
```

### Windows prerequisites

- **OS**: Windows x64
- **Compiler**: MSVC (`cl.exe`) or Clang (`clang-cl.exe`) with C++23 support
- **Tools**: CMake 3.22+, Ninja, [vcpkg](https://github.com/microsoft/vcpkg) (`VCPKG_ROOT` set)
- **Graphics**: [Vulkan SDK](https://vulkan.lunarg.com/) 1.3+ and a ray-tracing-capable GPU (`VK_KHR_ray_tracing_pipeline`, `VK_KHR_ray_query`)

### Configure & Build on Windows with CMake Presets

See [`CMakePresets.json`](CMakePresets.json) for all configurations, including Debug, Release, AddressSanitizer (`-Asan`), and Tracy CPU/memory profiling (`-Tracy`).

```powershell
# Configure (e.g., Release with Clang or Debug with MSVC)
cmake --preset x64-Release-Clang
# or: cmake --preset x64-Debug-MSVC

# Build RenderLab
cmake --build out/build/x64-Release-Clang --target renderlab

# Build and run the test suite
cmake --build out/build/x64-Debug-MSVC
ctest --test-dir out/build/x64-Debug-MSVC --output-on-failure
```

### Enable DLSS Super Resolution and DLAA on Windows x64

Set `SOUL_DLSS_SDK` to the [NVIDIA DLSS SDK](https://github.com/NVIDIA/DLSS) root
when configuring CMake. These commands use SDK v310.9.16 and the static MSVC runtime.

```powershell
git clone --depth 1 --branch v310.9.16 --filter=blob:none --sparse https://github.com/NVIDIA/DLSS.git out/ngx
git -C out/ngx sparse-checkout set --no-cone '/include/' '/lib/Windows_x86_64/x64/nvsdk_ngx_s*.lib' '/lib/Windows_x86_64/rel/nvngx_dlss.dll' '/LICENSE.txt'
cmake --preset x64-Release-MSVC -DSOUL_DLSS_SDK="$PWD/out/ngx"
cmake --build out/build/x64-Release-MSVC --target renderlab
```

CMake copies `nvngx_dlss.dll` next to the executable. Launch RenderLab in that directory
and open the viewport. Choose a mode under **Render Pipeline > Anti-aliasing**.
TAA is the default. DLAA also runs at native resolution. DLSS Quality, Balanced and
Performance upscale a smaller image. Camera jitter stays on in every mode.
RenderLab uses TAA when the SDK or device support is missing.

The `viewport` is the internal render resolution. The `display_size` is the output resolution.
For example, DLSS Quality can render at 1280×720 and display at 1920×1080. See
[RenderLab's coordinate guide](renderlab/editor/gui/README.md#display-size-and-viewport)
for picking, depth sampling and jitter.

Keep the viewport visible when switching modes. After the first successful NGX evaluation,
RenderLab logs the render and output resolutions. The lighting passes use 8x8 tiles,
so RenderLab rounds each render dimension to a multiple of eight.

To check for shimmer, hold the camera still with a window frame against the sky.
The edges should settle even when the pointer hovers over the viewport. Moving sideways
should shift the frame against the sky. Rotating the camera should move both.
