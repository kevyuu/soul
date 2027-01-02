#include <slang.h>
#include <gtest/gtest.h>
#include <slang-com-ptr.h>

#include "core/array.h"
#include "core/vector.h"
#include "gpu/constant.h"
#include "gpu/impl/vulkan/shader_compiler.h"
#include "gpu/sl_type.h"
#include "handle_types.shared.hlsl"
#include "render_nodes/tone_map/tone_map.shared.hlsl"

namespace soul::gpu
{
  namespace
  {
    template <typename T, usize Size, usize Alignment>
    constexpr bool shared_layout_v =
      std::is_standard_layout_v<T> && std::is_trivially_copyable_v<T> && sizeof(T) == Size &&
      alignof(T) == Alignment;

    static_assert(shared_layout_v<TextureHandles, 148, 4>);
    static_assert(shared_layout_v<FilterParams, 16, 4>);
    static_assert(shared_layout_v<FilterPC, 24, 8>);
    static_assert(shared_layout_v<HandleLayout, 64, 8>);
    static_assert(shared_layout_v<soulsl::SamplerHandle, 4, 4>);
    static_assert(shared_layout_v<soulsl::TlasHandle, 8, 8>);
    static_assert(shared_layout_v<soulsl::ReadPtr<FilterParams>, 8, 8>);
    static_assert(shared_layout_v<soulsl::RWPtr<f32>, 8, 8>);
    static_assert(!std::is_constructible_v<soulsl::TlasHandle, SampledImageHandle>);
    static_assert(!std::is_constructible_v<soulsl::TlasHandle, GPUAddress>);
    static_assert(!std::is_assignable_v<soulsl::ReadPtr<u32>&, u32*>);
    static_assert(!std::is_assignable_v<soulsl::RWPtr<f32>&, soulsl::ReadPtr<f32>>);
    static_assert(!std::is_assignable_v<soulsl::ReadPtr<u32>&, soulsl::ReadPtr<f32>>);

    using Image = soulsl::Texture2DHandle<f32>;
    static_assert(!std::is_assignable_v<Image&, StorageImageHandle>);
    static_assert(!std::is_assignable_v<Image&, soulsl::RWTexture2DHandle<f32>>);
    static_assert(!std::is_assignable_v<Image&, soulsl::TextureCubeHandle<f32>>);
    static_assert(!std::is_assignable_v<Image&, soulsl::Texture2DHandle<u32>>);
    static_assert(!std::is_assignable_v<Image&, soulsl::Texture2DHandle<f32, 0, 1>>);
    static_assert(
      !std::is_assignable_v<soulsl::Texture2DMSHandle<f32, 2>&, soulsl::Texture2DMSHandle<f32, 4>>);

    constexpr auto TEXTURE_OFFSETS = Array{
      offsetof(TextureHandles, texture_1d),
      offsetof(TextureHandles, texture_1d_array),
      offsetof(TextureHandles, texture_2d),
      offsetof(TextureHandles, texture_2d_array),
      offsetof(TextureHandles, texture_2d_ms),
      offsetof(TextureHandles, texture_2d_ms_array),
      offsetof(TextureHandles, texture_3d),
      offsetof(TextureHandles, texture_cube),
      offsetof(TextureHandles, texture_cube_array),
      offsetof(TextureHandles, depth_texture_1d),
      offsetof(TextureHandles, depth_texture_1d_array),
      offsetof(TextureHandles, depth_texture_2d),
      offsetof(TextureHandles, depth_texture_2d_array),
      offsetof(TextureHandles, depth_texture_2d_ms),
      offsetof(TextureHandles, depth_texture_2d_ms_array),
      offsetof(TextureHandles, depth_texture_3d),
      offsetof(TextureHandles, depth_texture_cube),
      offsetof(TextureHandles, depth_texture_cube_array),
      offsetof(TextureHandles, rw_texture_1d),
      offsetof(TextureHandles, rw_texture_1d_array),
      offsetof(TextureHandles, rw_texture_2d),
      offsetof(TextureHandles, rw_texture_2d_array),
      offsetof(TextureHandles, rw_texture_2d_ms),
      offsetof(TextureHandles, rw_texture_2d_ms_array),
      offsetof(TextureHandles, rw_texture_3d),
      offsetof(TextureHandles, w_texture_1d),
      offsetof(TextureHandles, w_texture_1d_array),
      offsetof(TextureHandles, w_texture_2d),
      offsetof(TextureHandles, w_texture_2d_array),
      offsetof(TextureHandles, w_texture_3d),
      offsetof(TextureHandles, rasterizer_ordered_texture_1d),
      offsetof(TextureHandles, rasterizer_ordered_texture_1d_array),
      offsetof(TextureHandles, rasterizer_ordered_texture_2d),
      offsetof(TextureHandles, rasterizer_ordered_texture_2d_array),
      offsetof(TextureHandles, rasterizer_ordered_texture_3d),
      offsetof(TextureHandles, feedback_texture_2d),
      offsetof(TextureHandles, feedback_texture_2d_array)};
    constexpr auto PARAM_OFFSETS = Array{
      offsetof(FilterParams, source),
      offsetof(FilterParams, sampler),
      offsetof(FilterParams, gain),
      offsetof(FilterParams, mip_level)};
    constexpr auto PC_OFFSETS = Array{
      offsetof(FilterPC, filters),
      offsetof(FilterPC, results),
      offsetof(FilterPC, output_image),
      offsetof(FilterPC, index)};
    constexpr auto LAYOUT_OFFSETS = Array{
      offsetof(HandleLayout, index),
      offsetof(HandleLayout, textures),
      offsetof(HandleLayout, filters),
      offsetof(HandleLayout, tlas),
      offsetof(HandleLayout, output)};

    static_assert(
      []
      {
        for (usize i = 0; i < TEXTURE_OFFSETS.size(); ++i)
        {
          if (TEXTURE_OFFSETS[i] != i * 4)
          {
            return false;
          }
        }
        return TEXTURE_OFFSETS.size() == 37;
      }());
    static_assert(
      PARAM_OFFSETS[0] == 0 && PARAM_OFFSETS[1] == 4 && PARAM_OFFSETS[2] == 8 &&
      PARAM_OFFSETS[3] == 12);
    static_assert(
      PC_OFFSETS[0] == 0 && PC_OFFSETS[1] == 8 && PC_OFFSETS[2] == 16 && PC_OFFSETS[3] == 20);
    static_assert(
      LAYOUT_OFFSETS[1] == 8 && LAYOUT_OFFSETS[2] == 16 && LAYOUT_OFFSETS[3] == 48 &&
      LAYOUT_OFFSETS[4] == 56);

    template <typename T, usize N>
    void check_reflection(
      slang::ProgramLayout* program, const char* name, const Array<usize, N>& offsets)
    {
      SCOPED_TRACE(name);
      auto* type = program->findTypeByName(name);
      ASSERT_NE(type, nullptr);
      auto* layout = program->getTypeLayout(type);
      ASSERT_NE(layout, nullptr);
      EXPECT_EQ(layout->getSize(), sizeof(T));
      EXPECT_EQ(layout->getStride(), sizeof(T));
      EXPECT_EQ(layout->getAlignment(), alignof(T));
      ASSERT_EQ(layout->getFieldCount(), N);
      for (u32 i = 0; i < N; ++i)
      {
        auto* field = layout->getFieldByIndex(i);
        EXPECT_EQ(field->getOffset(), offsets[i]) << field->getName();
        if constexpr (std::is_same_v<T, TextureHandles>)
        {
          EXPECT_EQ(field->getTypeLayout()->getSize(), 4u);
          EXPECT_EQ(field->getTypeLayout()->getAlignment(), 4);
        }
      }
      if constexpr (std::is_same_v<T, HandleLayout>)
      {
        const auto stride = layout->getFieldByIndex(2)->getTypeLayout()->getElementStride(
          SLANG_PARAMETER_CATEGORY_UNIFORM);
        EXPECT_EQ(stride, sizeof(FilterParams));
      }
    }

    auto compile_fixture(bool layout)
    {
      const auto root = Path::From("."_str);
      const auto file = ShaderSource::From(
        ShaderFile{
          .path = Path::From(SOUL_PROJECT_SOURCE_DIR "test/handle_types.shared.hlsl"_str)});
      const ShaderEntryPoint entry{ShaderStage::COMPUTE, "cs_main"_str};
      const ShaderDefine define{String::From("SOUL_TEST_LAYOUT"_str), String::From("1"_str)};
      return impl::compile_program({
        .search_paths   = u32cspan(&root, 1),
        .shader_defines = u32cspan(&define, layout ? 1u : 0u),
        .sources        = u32cspan(&file, 1),
        .entry_points   = u32cspan(&entry, 1),
      });
    }

    constexpr u32 OP_CAPABILITY                          = 17;
    constexpr u32 OP_TYPE_IMAGE                          = 25;
    constexpr u32 OP_TYPE_SAMPLER                        = 26;
    constexpr u32 OP_TYPE_ARRAY                          = 28;
    constexpr u32 OP_TYPE_RUNTIME_ARRAY                  = 29;
    constexpr u32 OP_TYPE_STRUCT                         = 30;
    constexpr u32 OP_TYPE_POINTER                        = 32;
    constexpr u32 OP_VARIABLE                            = 59;
    constexpr u32 OP_STORE                               = 62;
    constexpr u32 OP_PTR_ACCESS_CHAIN                    = 67;
    constexpr u32 OP_DECORATE                            = 71;
    constexpr u32 OP_MEMBER_DECORATE                     = 72;
    constexpr u32 OP_SAMPLED_IMAGE                       = 86;
    constexpr u32 OP_IMAGE_SAMPLE_EXPLICIT_LOD           = 88;
    constexpr u32 OP_IMAGE_WRITE                         = 99;
    constexpr u32 OP_CONVERT_U_TO_ACCELERATION_STRUCTURE = 4447;
    constexpr u32 ARRAY_STRIDE                           = 6;
    constexpr u32 BINDING                                = 33;
    constexpr u32 DESCRIPTOR_SET                         = 34;
    constexpr u32 OFFSET                                 = 35;

    void visit_spirv(const Vector<u32>& code, auto visit)
    {
      ASSERT_GT(code.size(), 5u);
      ASSERT_EQ(code[0], 0x07230203u);
      for (usize i = 5; i < code.size();)
      {
        const u32 count = code[i] >> 16;
        ASSERT_GT(count, 0u);
        ASSERT_LE(i + count, code.size());
        visit(code[i] & 0xffff, u32cspan(code.data() + i, count));
        i += count;
      }
    }

    template <usize N>
    void check_spirv_layout(const Vector<u32>& code, const Array<usize, N>& offsets)
    {
      ASSERT_GT(code.size(), 5u);
      static_assert(N < 64);
      auto matches = Vector<u64>::WithSize(code[3]);
      bool found   = false;
      visit_spirv(
        code,
        [&](u32 op, auto words)
        {
          if (op == OP_MEMBER_DECORATE && words.size() == 5 && words[3] == OFFSET)
          {
            const auto member = words[2];
            ASSERT_LT(words[1], matches.size());
            if (member < N && words[4] == offsets[member])
            {
              matches[words[1]] |= u64(1) << member;
            }
          }
          if (op == OP_TYPE_STRUCT && words.size() == N + 2)
          {
            ASSERT_LT(words[1], matches.size());
            found |= matches[words[1]] == (u64(1) << N) - 1;
          }
        });
      EXPECT_TRUE(found) << "No matching SPIR-V layout for " << N << " members";
    }

    void check_descriptor_sets(const Vector<u32>& code)
    {
      ASSERT_GT(code.size(), 5u);
      const auto id_bound = code[3];
      auto expected_sets  = Vector<u32>::FillN(id_bound, BINDLESS_SET_COUNT);
      auto actual_sets    = Vector<u32>::FillN(id_bound, BINDLESS_SET_COUNT);
      u32 sets            = 0;
      u32 bindings        = 0;
      visit_spirv(
        code,
        [&](u32 op, auto words)
        {
          if (op == OP_DECORATE && words.size() == 4)
          {
            if (words[2] == DESCRIPTOR_SET)
            {
              ASSERT_LT(words[1], id_bound);
              ASSERT_LT(words[3], BINDLESS_SET_COUNT);
              actual_sets[words[1]] = words[3];
            }
            if (words[2] == BINDING)
            {
              EXPECT_EQ(words[3], 0u);
              ++bindings;
            }
          }
          if (op == OP_TYPE_SAMPLER && words.size() == 2)
          {
            ASSERT_LT(words[1], id_bound);
            expected_sets[words[1]] = SAMPLER_DESCRIPTOR_SET_INDEX;
          }
          if (op == OP_TYPE_IMAGE && words.size() >= 9)
          {
            ASSERT_LT(words[1], id_bound);
            ASSERT_TRUE(words[7] == 1 || words[7] == 2);
            expected_sets[words[1]] = words[7] == 1 ? SAMPLED_IMAGE_DESCRIPTOR_SET_INDEX
                                                    : STORAGE_IMAGE_DESCRIPTOR_SET_INDEX;
          }
          if (op == OP_TYPE_RUNTIME_ARRAY || op == OP_TYPE_ARRAY || op == OP_TYPE_POINTER)
          {
            const auto element = op == OP_TYPE_POINTER ? 3u : 2u;
            ASSERT_GT(words.size(), element);
            ASSERT_LT(words[1], id_bound);
            ASSERT_LT(words[element], id_bound);
            expected_sets[words[1]] = expected_sets[words[element]];
          }
          if (op == OP_VARIABLE && words.size() >= 4)
          {
            ASSERT_LT(words[1], id_bound);
            ASSERT_LT(words[2], id_bound);
            const auto set = actual_sets[words[2]];
            if (set != BINDLESS_SET_COUNT)
            {
              EXPECT_EQ(set, expected_sets[words[1]]);
              sets |= 1u << set;
            }
          }
        });
      EXPECT_EQ(sets, 0b111u);
      EXPECT_EQ(bindings, 3u);
    }

    void check_stride(const Vector<u32>& code, u32 type, usize expected)
    {
      ASSERT_GT(code.size(), 5u);
      auto strides = Vector<u32>::WithSize(code[3]);
      bool found   = false;
      visit_spirv(
        code,
        [&](u32 op, auto words)
        {
          if (op == OP_DECORATE && words.size() == 4 && words[2] == ARRAY_STRIDE)
          {
            ASSERT_LT(words[1], strides.size());
            strides[words[1]] = words[3];
          }
          if (op == type && words.size() == 4)
          {
            ASSERT_LT(words[1], strides.size());
            found |= strides[words[1]] == expected;
          }
        });
      EXPECT_TRUE(found) << "Missing SPIR-V stride " << expected;
    }
  } // namespace

  TEST(ShaderCompiler, SharedHandlePayloads)
  {
    const FilterPC empty{};
    EXPECT_TRUE(empty.filters.is_null());
    EXPECT_TRUE(empty.results.is_null());
    EXPECT_TRUE(empty.output_image.is_null());
    EXPECT_EQ(empty.output_image.value.id, 0xffffffffu);
    EXPECT_EQ(empty.filters.value.id, 0u);
    EXPECT_TRUE(soulsl::SamplerHandle().is_null());
    EXPECT_TRUE(soulsl::TlasHandle().is_null());
    const FilterPC pc{GPUAddress(0x100000000ull), GPUAddress(16), StorageImageHandle(0), 3};
    EXPECT_TRUE(pc.filters.is_valid());
    EXPECT_TRUE(pc.results.is_valid());
    EXPECT_TRUE(pc.output_image.is_valid());
    EXPECT_EQ(pc.filters.value.id, 0x100000000ull);
  }

  TEST(ShaderCompiler, SharedHandleReflection)
  {
    Slang::ComPtr<slang::IGlobalSession> global;
    ASSERT_TRUE(SLANG_SUCCEEDED(slang::createGlobalSession(global.writeRef())));
    Slang::ComPtr<slang::ISession> session;
    const char* paths[] = {SOUL_PROJECT_SOURCE_DIR "soul/shaders", SOUL_PROJECT_SOURCE_DIR "test"};
    slang::SessionDesc config;
    config.searchPaths     = paths;
    config.searchPathCount = std::size(paths);
    ASSERT_TRUE(impl::create_shader_session(*global.get(), config, session.writeRef()));
    Slang::ComPtr<slang::IBlob> diagnostics;
    auto* module = session->loadModuleFromSourceString(
      "fixtures",
      "fixtures.slang",
      "#include \"handle_types.shared.hlsl\"\n",
      diagnostics.writeRef());
    ASSERT_NE(module, nullptr)
      << (diagnostics ? static_cast<const char*>(diagnostics->getBufferPointer()) : "");
    auto* layout = module->getLayout();
    ASSERT_NE(layout, nullptr);
    check_reflection<TextureHandles>(layout, "TextureHandles", TEXTURE_OFFSETS);
    check_reflection<FilterParams>(layout, "FilterParams", PARAM_OFFSETS);
    check_reflection<FilterPC>(layout, "FilterPC", PC_OFFSETS);
    check_reflection<HandleLayout>(layout, "HandleLayout", LAYOUT_OFFSETS);
  }

  TEST(ShaderCompiler, NestedHandleLayout)
  {
    auto result = compile_fixture(true);
    ASSERT_TRUE(result.is_ok());
    const auto& code = result.ok_ref()[0].code;
    check_spirv_layout(code, TEXTURE_OFFSETS);
    check_spirv_layout(code, LAYOUT_OFFSETS);
    check_spirv_layout(code, PARAM_OFFSETS);
    check_stride(code, OP_TYPE_ARRAY, sizeof(FilterParams));
    check_stride(code, OP_TYPE_POINTER, sizeof(TextureHandles));
  }

  TEST(ShaderCompiler, SharedHandlesAndPointers)
  {
    auto result = compile_fixture(false);
    ASSERT_TRUE(result.is_ok());
    const auto& code = result.ok_ref()[0].code;
    check_spirv_layout(code, PC_OFFSETS);
    check_spirv_layout(code, PARAM_OFFSETS);
    check_stride(code, OP_TYPE_POINTER, sizeof(FilterParams));
    check_stride(code, OP_TYPE_POINTER, sizeof(f32));
    check_descriptor_sets(code);
    u32 accesses            = 0;
    bool cube               = false;
    bool sampler            = false;
    bool sample             = false;
    bool store              = false;
    bool image_write        = false;
    bool sampled_nonuniform = false;
    bool storage_nonuniform = false;
    visit_spirv(
      code,
      [&](u32 op, auto words)
      {
        if (op == OP_CAPABILITY && words.size() == 2)
        {
          sampled_nonuniform |= words[1] == 5307;
          storage_nonuniform |= words[1] == 5309;
        }
        cube |= op == OP_TYPE_IMAGE && words.size() >= 4 && words[3] == 3;
        sampler |= op == OP_SAMPLED_IMAGE;
        sample |= op == OP_IMAGE_SAMPLE_EXPLICIT_LOD;
        store |= op == OP_STORE;
        image_write |= op == OP_IMAGE_WRITE;
        accesses += op == OP_PTR_ACCESS_CHAIN;
      });
    EXPECT_EQ(accesses, 2u);
    EXPECT_TRUE(cube && sampler && sample);
    EXPECT_TRUE(store && image_write);
    EXPECT_TRUE(sampled_nonuniform && storage_nonuniform);
  }

  TEST(ShaderCompiler, SharedPushConstantOffsets)
  {
    const auto root = Path::From("."_str);
    const auto file = ShaderSource::From(
      ShaderFile{.path = Path::From("render_nodes/tone_map/tone_map_main.hlsl"_str)});
    const ShaderEntryPoint entry{ShaderStage::COMPUTE, "cs_main"_str};
    auto result = impl::compile_program({
      .search_paths = u32cspan(&root, 1),
      .sources      = u32cspan(&file, 1),
      .entry_points = u32cspan(&entry, 1),
    });
    ASSERT_TRUE(result.is_ok());
    ASSERT_EQ(result.ok_ref().size(), 1);
    const auto& code = result.ok_ref()[0].code;
    check_spirv_layout(
      code, Array{offsetof(ToneMapPC, input_texture), offsetof(ToneMapPC, output_texture)});
  }

  TEST(ShaderCompiler, DdgiRayTracingStagesKeepShaderTableOrder)
  {
    const auto root = Path::From("."_str);
    const auto file = ShaderSource::From(
      ShaderFile{.path = Path::From("render_nodes/ddgi/ray_trace_main.hlsl"_str)});
    const auto entries = Array{
      ShaderEntryPoint{ShaderStage::RAYGEN, "rgen_main"_str},
      ShaderEntryPoint{ShaderStage::MISS, "rmiss_main"_str},
      ShaderEntryPoint{ShaderStage::CLOSEST_HIT, "rchit_main"_str},
    };
    auto result = impl::compile_program({
      .search_paths = u32cspan(&root, 1),
      .sources      = u32cspan(&file, 1),
      .entry_points = entries.cspan<u32>(),
    });
    ASSERT_TRUE(result.is_ok());
    ASSERT_EQ(result.ok_ref().size(), entries.size());
    bool uses_address = false;
    visit_spirv(
      result.ok_ref()[0].code,
      [&](u32 op, auto words)
      {
        uses_address |= op == OP_CONVERT_U_TO_ACCELERATION_STRUCTURE;
        if (op == OP_DECORATE && words.size() == 4 && words[2] == DESCRIPTOR_SET)
        {
          EXPECT_LT(words[3], BINDLESS_SET_COUNT);
        }
      });
    EXPECT_TRUE(uses_address);
    for (usize i = 0; i < entries.size(); ++i)
    {
      const auto& shader = result.ok_ref()[i];
      EXPECT_EQ(shader.stage, entries[i].stage);
      EXPECT_TRUE(shader.entry_point == String::From(entries[i].name));
      ASSERT_GT(shader.code.size(), 5);
      EXPECT_EQ(shader.code[0], 0x07230203u);
    }
  }

  TEST(ShaderCompiler, HybridTemporalPasses)
  {
    const auto root = Path::From("."_str);
    const ShaderEntryPoint entry{ShaderStage::COMPUTE, "cs_main"_str};
    constexpr auto paths = Array{
      "render_nodes/rt_reflection/temporal_accumulation_main.hlsl"_str,
      "render_nodes/rtao/temporal_accumulation_main.hlsl"_str,
      "render_nodes/shadow/temporal_denoise_main.hlsl"_str,
      "render_nodes/taa/taa_main.hlsl"_str,
      "render_nodes/dlss/motion.hlsl"_str,
      "render_nodes/dlss/fallback.hlsl"_str,
    };
    for (const auto path : paths)
    {
      const auto file   = ShaderSource::From(ShaderFile{.path = Path::From(path)});
      const auto result = impl::compile_program({
        .search_paths = u32cspan(&root, 1),
        .sources      = u32cspan(&file, 1),
        .entry_points = u32cspan(&entry, 1),
      });
      ASSERT_TRUE(result.is_ok()) << path.c_str();
      ASSERT_EQ(result.ok_ref().size(), 1);
      EXPECT_EQ(result.ok_ref()[0].stage, ShaderStage::COMPUTE);
    }
  }

  TEST(ShaderCompiler, InMemorySourceIncludesResourcesExplicitly)
  {
    const auto roots =
      Array{Path::From("."_str), Path::From(SOUL_PROJECT_SOURCE_DIR "sample/common/shaders"_str)};
    const auto source = ShaderSource::From(ShaderString{String::From(R"SLANG(
#ifdef SOULSL_INLINE
#error Unexpected implicit resource definitions
#endif
#include "soul.slangh"
#include "soul.slangh"
#include "gui.shared.hlsl"
#include "gui.shared.hlsl"
#include "texture.shared.hlsl"
#include "texture.shared.hlsl"
[numthreads(1, 1, 1)]
void cs_main() { let tex : soulsl::Texture2DHandle<vec4f32> = { soulsl::UINT_MAX }; }
)SLANG"_str)});
    const ShaderEntryPoint entry{ShaderStage::COMPUTE, "cs_main"_str};
    const auto result = impl::compile_program({
      .search_paths = roots.cspan<u32>(),
      .sources      = u32cspan(&source, 1),
      .entry_points = u32cspan(&entry, 1),
    });
    ASSERT_TRUE(result.is_ok());
    EXPECT_EQ(result.ok_ref().size(), 1);
  }

  TEST(ShaderCompiler, InvalidHandleConversions)
  {
    constexpr auto statements = Array{
      "soulsl::SamplerHandle a; soulsl::TlasHandle b = a;"_str,
      "soulsl::TlasHandle a; soulsl::SamplerHandle b = a;"_str,
      "soulsl::ReadPtr<u32> a; soulsl::RWPtr<u32> b = a;"_str,
      "soulsl::TextureCubeHandle<f32> a; soulsl::Texture2DHandle<f32> b = a;"_str,
      "soulsl::RWTexture2DHandle<f32> a; soulsl::Texture2DHandle<f32> b = a;"_str,
      "soulsl::Texture2DHandle<u32> a; soulsl::Texture2DHandle<f32> b = a;"_str,
      "soulsl::Texture2DMSHandle<f32, 2> a; soulsl::Texture2DMSHandle<f32, 4> b = a;"_str,
      "soulsl::Texture2DHandle<f32, 0, 1> a; soulsl::Texture2DHandle<f32> b = a;"_str,
      "soulsl::FeedbackTexture2DHandle<vec4f32> a; a.get();"_str,
      "soulsl::RasterizerOrderedTexture2DHandle<f32> a; a.get();"_str,
    };
    const auto root = Path::From("."_str);
    const ShaderEntryPoint entry{ShaderStage::COMPUTE, "cs_main"_str};
    for (const auto statement : statements)
    {
      auto text =
        String::From("#include \"soul.slangh\"\n[numthreads(1,1,1)] void cs_main() {"_str);
      text.append(statement.c_str());
      text.append("}");
      const auto source = ShaderSource::From(ShaderString{std::move(text)});
      const auto result = impl::compile_program({
        .search_paths = u32cspan(&root, 1),
        .sources      = u32cspan(&source, 1),
        .entry_points = u32cspan(&entry, 1),
      });
      EXPECT_TRUE(result.is_err()) << statement.c_str();
    }
  }

  TEST(ShaderCompiler, ReadPtrRejectsWrites)
  {
    constexpr auto writes = Array{
      "*pc.value = 1;"_str,
      "pc.values[pc.index] = 1;"_str,
      "InterlockedAdd(pc.values[pc.index], 1u);"_str,
    };
    const auto root = Path::From("."_str);
    const ShaderEntryPoint entry{ShaderStage::COMPUTE, "cs_main"_str};
    for (const auto write : writes)
    {
      auto text = String::From(R"SLANG(
#include "soul.slangh"
struct PC { soulsl::ReadPtr<u32> value; soulsl::ReadPtr<u32> values; u32 index; };
[[vk::push_constant]] PC pc;
[numthreads(1, 1, 1)]
void cs_main() {
)SLANG"_str);
      text.append(write.c_str());
      text.append("}");
      const auto source = ShaderSource::From(ShaderString{std::move(text)});
      const auto result = impl::compile_program({
        .search_paths = u32cspan(&root, 1),
        .sources      = u32cspan(&source, 1),
        .entry_points = u32cspan(&entry, 1),
      });
      EXPECT_TRUE(result.is_err()) << write.c_str();
    }
  }

  TEST(ShaderCompiler, InMemorySourceRejectsMissingEntryPoint)
  {
    const auto source =
      ShaderSource::From(ShaderString{String::From("[numthreads(1, 1, 1)] void cs_main() {}"_str)});
    const ShaderEntryPoint entry{ShaderStage::COMPUTE, "missing"_str};
    auto result = impl::compile_program({
      .sources      = u32cspan(&source, 1),
      .entry_points = u32cspan(&entry, 1),
    });
    EXPECT_TRUE(result.is_err());
  }
} // namespace soul::gpu
