#include "soul.slangh"

struct FilterParams
{
  soulsl::TextureCubeHandle<vec4f32> source;
  soulsl::SamplerHandle sampler;
  f32 gain;
  u32 mip_level;
};

struct FilterPC
{
  soulsl::ReadPtr<FilterParams> filters;
  soulsl::RWPtr<f32> results;
  soulsl::RWTexture2DHandle<vec4f32> output_image;
  u32 index;
};

struct TextureHandles
{
  soulsl::Texture1DHandle<vec4f32> texture_1d;
  soulsl::Texture1DArrayHandle<vec4f32> texture_1d_array;
  soulsl::Texture2DHandle<vec4f32> texture_2d;
  soulsl::Texture2DArrayHandle<vec4f32> texture_2d_array;
  soulsl::Texture2DMSHandle<vec4f32, 4> texture_2d_ms;
  soulsl::Texture2DMSArrayHandle<vec4f32> texture_2d_ms_array;
  soulsl::Texture3DHandle<vec4f32> texture_3d;
  soulsl::TextureCubeHandle<vec4f32> texture_cube;
  soulsl::TextureCubeArrayHandle<vec4f32> texture_cube_array;
  soulsl::DepthTexture1DHandle<0> depth_texture_1d;
  soulsl::DepthTexture1DArrayHandle<0> depth_texture_1d_array;
  soulsl::DepthTexture2DHandle<0> depth_texture_2d;
  soulsl::DepthTexture2DArrayHandle<0> depth_texture_2d_array;
  soulsl::DepthTexture2DMSHandle<0> depth_texture_2d_ms;
  soulsl::DepthTexture2DMSArrayHandle<0> depth_texture_2d_ms_array;
  soulsl::DepthTexture3DHandle<0> depth_texture_3d;
  soulsl::DepthTextureCubeHandle<0> depth_texture_cube;
  soulsl::DepthTextureCubeArrayHandle<0> depth_texture_cube_array;
  soulsl::RWTexture1DHandle<vec4f32> rw_texture_1d;
  soulsl::RWTexture1DArrayHandle<vec4f32> rw_texture_1d_array;
  soulsl::RWTexture2DHandle<vec4f32, 0, 1> rw_texture_2d;
  soulsl::RWTexture2DArrayHandle<vec4f32> rw_texture_2d_array;
  soulsl::RWTexture2DMSHandle<vec4f32> rw_texture_2d_ms;
  soulsl::RWTexture2DMSArrayHandle<vec4f32> rw_texture_2d_ms_array;
  soulsl::RWTexture3DHandle<vec4f32> rw_texture_3d;
  soulsl::WTexture1DHandle<vec4f32> w_texture_1d;
  soulsl::WTexture1DArrayHandle<vec4f32> w_texture_1d_array;
  soulsl::WTexture2DHandle<vec4f32> w_texture_2d;
  soulsl::WTexture2DArrayHandle<vec4f32> w_texture_2d_array;
  soulsl::WTexture3DHandle<vec4f32> w_texture_3d;
  soulsl::RasterizerOrderedTexture1DHandle<vec4f32> rasterizer_ordered_texture_1d;
  soulsl::RasterizerOrderedTexture1DArrayHandle<vec4f32> rasterizer_ordered_texture_1d_array;
  soulsl::RasterizerOrderedTexture2DHandle<vec4f32> rasterizer_ordered_texture_2d;
  soulsl::RasterizerOrderedTexture2DArrayHandle<vec4f32> rasterizer_ordered_texture_2d_array;
  soulsl::RasterizerOrderedTexture3DHandle<vec4f32> rasterizer_ordered_texture_3d;
  soulsl::FeedbackTexture2DHandle<vec4f32> feedback_texture_2d;
  soulsl::FeedbackTexture2DArrayHandle<vec4f32> feedback_texture_2d_array;
};

struct HandleLayout
{
  u32 index;
  soulsl::ReadPtr<TextureHandles> textures;
  FilterParams filters[2];
  soulsl::TlasHandle tlas;
  soulsl::RWPtr<u32> output;
};

#ifdef __SLANG__
#ifdef SOUL_TEST_LAYOUT
[[vk::push_constant]] HandleLayout layout_pc;

[numthreads(1, 1, 1)]
void cs_main()
{
  let record = layout_pc.textures[layout_pc.index];
  let filter = layout_pc.filters[layout_pc.index % 2];
  layout_pc.output[0] = record.texture_1d.index + filter.mip_level + u32(layout_pc.tlas.address);
}
#else
[[vk::push_constant]] FilterPC pc;

[numthreads(1, 1, 1)]
void cs_main()
{
  let f = pc.filters[pc.index];
  let direction = vec3f32(1, 0, 0);
  let color = f.source.get().SampleLevel(f.sampler.get(), direction, f.mip_level) * f.gain;
  pc.results[pc.index] = color.x;
  pc.output_image.get()[vec2u32(pc.index, 0)] = color;
}
#endif
#endif
