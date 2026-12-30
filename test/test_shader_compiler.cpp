#include <gtest/gtest.h>

#include "core/array.h"
#include "gpu/impl/vulkan/shader_compiler.h"
#include "gpu/sl_type.h"
#include "render_nodes/tone_map/tone_map.shared.hlsl"

namespace soul::gpu
{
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
    ASSERT_GT(code.size(), 5);
    ASSERT_EQ(code[0], 0x07230203u);
    // ToneMapPC is the only structure with two fields in this shader. Verify the
    // actual SPIR-V decoration, since compiling successfully doesn't check the ABI.
    constexpr u32 OP_MEMBER_DECORATE = 72;
    constexpr u32 OFFSET             = 35;
    bool found                       = false;
    for (usize i = 5; i < code.size();)
    {
      const u32 count = code[i] >> 16;
      ASSERT_GT(count, 0u);
      ASSERT_LE(i + count, code.size());
      if (
        (code[i] & 0xffff) == OP_MEMBER_DECORATE && count == 5 && code[i + 2] == 1 &&
        code[i + 3] == OFFSET)
      {
        EXPECT_EQ(code[i + 4], offsetof(ToneMapPC, output_texture));
        found = true;
      }
      i += count;
    }
    EXPECT_TRUE(found);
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
      const auto file = ShaderSource::From(ShaderFile{.path = Path::From(path)});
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
    const auto root   = Path::From("."_str);
    const auto source = ShaderSource::From(ShaderString{String::From(R"SLANG(
#ifdef SOULSL_INLINE
#error Unexpected implicit resource definitions
#endif
#include "soul.slangh"
#include "soul.slangh"
[numthreads(1, 1, 1)]
void cs_main() { soulsl::DescriptorID id = soulsl::DESCRIPTOR_ID_NULL; }
)SLANG"_str)});
    const ShaderEntryPoint entry{ShaderStage::COMPUTE, "cs_main"_str};
    const auto result = impl::compile_program({
      .search_paths = u32cspan(&root, 1),
      .sources      = u32cspan(&source, 1),
      .entry_points = u32cspan(&entry, 1),
    });
    ASSERT_TRUE(result.is_ok());
    EXPECT_EQ(result.ok_ref().size(), 1);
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
