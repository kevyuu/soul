#ifndef RENDERLAB_RT_REFLECTION_SHARED_HLSL
#define RENDERLAB_RT_REFLECTION_SHARED_HLSL

#include "scene.hlsl"

#define MIRROR_REFLECTIONS_ROUGHNESS_THRESHOLD 0.05f
#define DDGI_REFLECTIONS_ROUGHNESS_THRESHOLD 0.75f

struct RayTracePC
{
  soulsl::ReadPtr<GPUScene> gpu_scene;
  soulsl::Texture2DHandle<vec4f32> sobol_texture;
  soulsl::Texture2DHandle<vec4f32> scrambling_ranking_texture;
  soulsl::Texture2DHandle<vec4f32> depth_gbuffer;
  soulsl::Texture2DHandle<vec4f32> normal_roughness_gbuffer;

  soulsl::RWTexture2DHandle<vec4f32> output_texture;

  u32 num_frames;
  f32 trace_normal_bias;
  f32 lobe_trim;
};

#define TEMPORAL_ACCUMULATION_WORK_GROUP_SIZE_X 8
#define TEMPORAL_ACCUMULATION_WORK_GROUP_SIZE_Y 8

struct TemporalAccumulationPC
{
  soulsl::ReadPtr<GPUScene> gpu_scene;

  // Current GBuffers
  soulsl::Texture2DHandle<vec4f32> current_normal_roughness_gbuffer;
  soulsl::Texture2DHandle<vec4f32> current_motion_curve_gbuffer;
  soulsl::Texture2DHandle<u32> current_meshid_gbuffer;
  soulsl::Texture2DHandle<vec4f32> current_depth_gbuffer;

  // Prev GBuffers
  soulsl::Texture2DHandle<vec4f32> prev_normal_roughness_gbuffer;
  soulsl::Texture2DHandle<vec4f32> prev_motion_curve_gbuffer;
  soulsl::Texture2DHandle<u32> prev_meshid_gbuffer;
  soulsl::Texture2DHandle<vec4f32> prev_depth_gbuffer;

  soulsl::Texture2DHandle<vec4f32> ray_trace_result_texture;

  soulsl::RWTexture2DHandle<vec4f32> output_color_variance_texture;
  soulsl::RWTexture2DHandle<vec4f32> output_moments_texture;

  soulsl::Texture2DHandle<vec4f32> prev_color_variance_texture;
  soulsl::Texture2DHandle<vec4f32> prev_moments_texture;

  soulsl::RWPtr<DispatchArg> filter_dispatch_arg_buffer;
  soulsl::RWPtr<DispatchArg> copy_dispatch_arg_buffer;
  soulsl::RWPtr<vec2u32> filter_coords_buffer;
  soulsl::RWPtr<vec2u32> copy_coords_buffer;

  f32 alpha;
  f32 moments_alpha;
};

#define COPY_TILE_WORK_GROUP_SIZE_X 8
#define COPY_TILE_WORK_GROUP_SIZE_Y 8

struct CopyTilePC
{
  soulsl::Texture2DHandle<vec4f32> input_texture;
  soulsl::RWTexture2DHandle<vec4f32> output_texture;
  soulsl::ReadPtr<vec2u32> copy_coords_buffer;
};

#define FILTER_TILE_WORK_GROUP_SIZE_X 8
#define FILTER_TILE_WORK_GROUP_SIZE_Y 8

struct FilterTilePC
{
  soulsl::RWTexture2DHandle<vec4f32> output_texture;

  soulsl::ReadPtr<vec2u32> filter_coords_buffer;
  soulsl::Texture2DHandle<vec4f32> color_texture;
  soulsl::Texture2DHandle<vec4f32> gbuffer_normal_roughness;
  soulsl::Texture2DHandle<vec4f32> gbuffer_linear_z;
  soulsl::Texture2DHandle<vec4f32> moments_texture;

  i32 radius;
  i32 step_size;
  f32 phi_color;
  f32 phi_normal;
  f32 sigma_depth;
};
#endif
